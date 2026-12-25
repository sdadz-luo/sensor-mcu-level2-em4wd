/**
  * @file    screen.c
  * @brief   屏幕：IPS200PRO 启动页 + 阻塞式参数菜单（开始运行/模式选择/速度/转向增益/传感器数据/Flash 保存）
  *          + 演示模式运行页（遥控/定距跟随）；循迹运行期关屏且不使用按键
  * @author  sdadz-luo
  */

#include "headline.h"

/* ---- 屏幕布局（竖屏，x=8、宽 224 适配 240 像素宽）与按键索引（同 key.c） ---- */
#define SCREEN_BACKLIGHT       100U  /* 点亮背光（1~255） */
#define SCREEN_BACKLIGHT_OFF   0U    /* 发车关屏：背光 0，运行期不再刷新 */
#define SCREEN_TITLE_THICKNESS 30U   /* 标题栏厚度（像素） */
#define SCREEN_LABEL_X         8
#define SCREEN_LABEL_WIDTH     224U
#define SCREEN_LABEL_HEIGHT    24U
#define SCREEN_LABEL_FIRST_Y   44    /* 首行 y，避开标题栏 */
#define SCREEN_LABEL_ROW_STEP  30    /* 行间距（像素） */
#define SCREEN_COLOR_OK        0x07E0U /* RGB565 绿色 */

#define SCREEN_KEY_UP    0U
#define SCREEN_KEY_DOWN  1U
#define SCREEN_KEY_LEFT  2U
#define SCREEN_KEY_RIGHT 3U

/* ---- 菜单配置（速度以 m/s 调参；仅设置与显示两位小数，内部计算不舍入；调参不设上限） ---- */
#define SCREEN_MENU_ROW_MAX          8U     /* 标签/行数上限 */
#define SCREEN_MENU_TEXT_SIZE        48U    /* 单行文本缓冲（字节） */
#define SCREEN_MENU_STATUS_SIZE      32U    /* 系统页状态文本缓冲（字节） */
#define SCREEN_MENU_STEP_SPEED_MPS   0.01f  /* 速度菜单步长（0.01 m/s） */
#define SCREEN_MENU_STEP_STEER_KP    0.01f
#define SCREEN_MENU_STEP_STEER_KP2   0.01f
#define SCREEN_MENU_STEP_STEER_KD    0.01f
#define SCREEN_MENU_STEP_STEER_KD2   0.001f /* 陀螺阻尼项量级小 */
#define SCREEN_SENSOR_REFRESH_MS     100U   /* 传感器页刷新周期（ms） */

/* 菜单当前页面 */
typedef enum
{
    SCREEN_MENU_PAGE_MAIN = 0, /* 主菜单：开始运行 / 模式选择 / 速度参数 / 转向环参数 / 传感器数据 / 系统 */
    SCREEN_MENU_PAGE_MODE,     /* 模式选择子页：遥控模式 / 定距跟随 / 返回 */
    SCREEN_MENU_PAGE_SPEED,    /* 速度参数页：直道速度 / 弯道速度 */
    SCREEN_MENU_PAGE_STEER,    /* 转向环参数页：KP / KP2 / KD / KD2 */
    SCREEN_MENU_PAGE_SENSOR,   /* 传感器数据页：编码器与电磁原始/处理值（只读） */
    SCREEN_MENU_PAGE_SYSTEM    /* 系统页：保存参数 / 恢复默认 */
} ScreenMenuPage;

/* 按键位图：bit i 对应当前按下的键（1=按下），供菜单边沿检测 */
static uint8_t screen_keys_pressed(void)
{
    uint8_t mask = 0U;
    uint8_t i;

    for (i = 0U; i < KEY_COUNT; i++)
    {
        if (!key[i].key_sta) mask |= (uint8_t)(1U << i);
    }
    return mask;
}

static uint16_t screen_menu_page = 0U;     /* 参数设置页 ID */
static uint16_t screen_sensor_page = 0U;   /* 传感器数据页 ID */
static uint16_t screen_menu_labels[SCREEN_MENU_ROW_MAX];   /* 参数设置页行标签 ID 数组，下标即行号 */
static uint16_t screen_sensor_labels[SCREEN_MENU_ROW_MAX]; /* 传感器数据页行标签 ID 数组，下标即行号 */
static ScreenMenuPage screen_menu_current; /* 当前菜单页面 */
static uint8_t screen_menu_cursor;         /* 当前选中行号 */
static bool screen_menu_edit;              /* true 表示处于参数编辑态（上/下调整、左退出） */
static bool screen_menu_dirty;             /* 需要重绘菜单：状态变化后置位，绘制后清零 */
static char screen_menu_status[SCREEN_MENU_STATUS_SIZE]; /* 系统页状态提示（保存/恢复结果） */
static AppMode screen_menu_choice;         /* 菜单退出时返回的选定运行模式 */
static uint16_t screen_run_page = 0U;      /* 演示模式运行页 ID（首次进入遥控/定距跟随时创建） */
static uint16_t screen_run_labels[SCREEN_RUN_LINE_COUNT]; /* 演示模式运行页 5 行标签 */

/* 屏幕是发车必需外设：菜单期间任一发送/创建失败直接进 Error_Handler
   （此时 g_app_mode=APP_MODE_IDLE，TIM6 已使 PWM=0） */
static void screen_check_ok(bool ok)
{
    if (!ok) Error_Handler();
}

/* 按行号创建标签（row 从 0 开始） */
static uint16_t screen_create_label(uint8_t row)
{
    int16_t y = (int16_t)(SCREEN_LABEL_FIRST_Y + (int16_t)row * SCREEN_LABEL_ROW_STEP);
    return ips200pro_label_create(SCREEN_LABEL_X, y, SCREEN_LABEL_WIDTH, SCREEN_LABEL_HEIGHT);
}

bool screen_init(void)
{
    uint16_t page_main;
    uint16_t label_status;
    uint16_t label_cn;

    if (!ips200pro_set_direction(IPS200PRO_PORTRAIT))
    {
        return false;
    }
    if (!ips200pro_set_backlight(SCREEN_BACKLIGHT))
    {
        return false;
    }
    if (!ips200pro_page_set_title_position_width(IPS200PRO_TITLE_TOP, SCREEN_TITLE_THICKNESS))
    {
        return false;
    }
    page_main = ips200pro_page_create("IPS200PRO 自检");
    if (page_main == 0U)
    {
        return false;
    }

    label_status = screen_create_label(0U);
    label_cn = screen_create_label(1U);
    if ((label_status == 0U) || (label_cn == 0U))
    {
        return false;
    }

    if (!ips200pro_set_color(label_status, COLOR_FOREGROUND, SCREEN_COLOR_OK))
    {
        return false;
    }
    if (!ips200pro_label_show_string(label_status, "驱动自检 OK"))
    {
        return false;
    }
    if (!ips200pro_label_show_string(label_cn, "中文显示：速度 / 电磁 / 模式"))
    {
        return false;
    }
    return true;
}

/* ======================== 参数菜单 ======================== */

static uint8_t screen_menu_item_count(void)
{
    switch (screen_menu_current)
    {
        case SCREEN_MENU_PAGE_MAIN: return 6U;   /* 开始运行/模式选择/速度参数/转向环参数/传感器数据/系统 */
        case SCREEN_MENU_PAGE_MODE: return 3U;   /* 遥控模式/定距跟随/返回 */
        case SCREEN_MENU_PAGE_SPEED: return 3U;  /* 直道速度/弯道速度/返回 */
        case SCREEN_MENU_PAGE_STEER: return 5U;  /* KP/KP2/KD/KD2/返回 */
        case SCREEN_MENU_PAGE_SENSOR: return 0U; /* 只读页：左键返回，不使用光标 */
        case SCREEN_MENU_PAGE_SYSTEM: return 3U; /* 保存参数/恢复默认/返回 */
        default: return 0U;
    }
}

/* 浮点按定点整数格式化显示，避免引入浮点 printf */
static void screen_menu_format_fixed(char *dst, size_t size, float value, uint8_t decimals)
{
    uint32_t scale = 100U;
    float scaled;
    int32_t rounded;
    uint32_t magnitude;
    uint32_t whole;
    uint32_t frac;
    const char *sign = "";

    if (decimals == 3U)
    {
        scale = 1000U;
    }
    scaled = value * (float)scale;
    if (scaled >= 0.0f)
    {
        rounded = (int32_t)(scaled + 0.5f);
    }
    else
    {
        rounded = (int32_t)(scaled - 0.5f);
    }
    if (rounded < 0)
    {
        magnitude = (uint32_t)(-rounded);
        sign = "-";
    }
    else
    {
        magnitude = (uint32_t)rounded;
    }
    whole = magnitude / scale;
    frac = magnitude % scale;

    if (decimals == 3U)
    {
        snprintf(dst, size, "%s%lu.%03lu", sign, (unsigned long)whole, (unsigned long)frac);
    }
    else
    {
        snprintf(dst, size, "%s%lu.%02lu", sign, (unsigned long)whole, (unsigned long)frac);
    }
}

/* 速度设置值规整到 0.01 m/s 步进（仅设置/显示用，控制计算仍用未舍入值） */
static float screen_menu_round2(float value)
{
    float scaled = value * 100.0f;
    int32_t whole;

    if (scaled >= 0.0f)
    {
        whole = (int32_t)(scaled + 0.5f);
    }
    else
    {
        whole = (int32_t)(scaled - 0.5f);
    }

    return (float)whole / 100.0f;
}

static void screen_menu_adjust(bool increase)
{
    float delta_kp = -SCREEN_MENU_STEP_STEER_KP;
    float delta_kp2 = -SCREEN_MENU_STEP_STEER_KP2;
    float delta_kd = -SCREEN_MENU_STEP_STEER_KD;
    float delta_kd2 = -SCREEN_MENU_STEP_STEER_KD2;

    if (increase)
    {
        delta_kp = SCREEN_MENU_STEP_STEER_KP;
        delta_kp2 = SCREEN_MENU_STEP_STEER_KP2;
        delta_kd = SCREEN_MENU_STEP_STEER_KD;
        delta_kd2 = SCREEN_MENU_STEP_STEER_KD2;
    }

    if (screen_menu_current == SCREEN_MENU_PAGE_SPEED)
    {
        /* 速度上限不设限，仅限制不能减到负值；每次按键后规整到 0.01 m/s 步进精度 */
        if (screen_menu_cursor <= 1U)
        {
            float *speed = &g_app_params.turn_speed_mps;

            if (screen_menu_cursor == 0U)
            {
                speed = &g_app_params.cruise_speed_mps;
            }

            if (increase)
            {
                *speed = screen_menu_round2(*speed + SCREEN_MENU_STEP_SPEED_MPS);
            }
            else if (*speed >= SCREEN_MENU_STEP_SPEED_MPS)
            {
                *speed = screen_menu_round2(*speed - SCREEN_MENU_STEP_SPEED_MPS);
            }
            else
            {
                *speed = 0.0f;
            }
        }
    }
    else if (screen_menu_current == SCREEN_MENU_PAGE_STEER)
    {
        /* 调参不设限制：增益按步长自由增减（可正可负） */
        switch (screen_menu_cursor)
        {
            case 0U: g_app_params.steer_kp += delta_kp; break;
            case 1U: g_app_params.steer_kp2 += delta_kp2; break;
            case 2U: g_app_params.steer_kd += delta_kd; break;
            case 3U: g_app_params.steer_kd2 += delta_kd2; break;
            default: break;
        }
    }
}

/* 传感器数据页单行内容：直接读取编码器与电磁模块当前值 */
static void screen_sensor_draw_row(uint8_t row, char *buf, size_t size)
{
    char v1[16];
    char v2[16];
    uint16_t raw[EM_TRACK_CH_COUNT] = {0};
    int32_t fl;
    int32_t fr;
    int32_t bl;
    int32_t br;

    switch (row)
    {
        case 0U: /* 编码器原始计数增量（5 ms） */
            fl = encoder_get_delta(ENCODER_FL);
            fr = encoder_get_delta(ENCODER_FR);
            snprintf(buf, size, "编码器(5ms) FL:%ld FR:%ld", (long)fl, (long)fr);
            break;

        case 1U:
            bl = encoder_get_delta(ENCODER_BL);
            br = encoder_get_delta(ENCODER_BR);
            snprintf(buf, size, "编码器(5ms) BL:%ld BR:%ld", (long)bl, (long)br);
            break;

        case 2U: /* 编码器真实速度（m/s，显示两位小数） */
            screen_menu_format_fixed(v1, sizeof(v1), encoder_get_speed_mps(ENCODER_FL), 2U);
            screen_menu_format_fixed(v2, sizeof(v2), encoder_get_speed_mps(ENCODER_FR), 2U);
            snprintf(buf, size, "速度(m/s) FL:%s FR:%s", v1, v2);
            break;

        case 3U:
            screen_menu_format_fixed(v1, sizeof(v1), encoder_get_speed_mps(ENCODER_BL), 2U);
            screen_menu_format_fixed(v2, sizeof(v2), encoder_get_speed_mps(ENCODER_BR), 2U);
            snprintf(buf, size, "速度(m/s) BL:%s BR:%s", v1, v2);
            break;

        case 4U: /* 电磁原始数据：5 轮去极值平均后的四通道预归一化值 */
            (void)em_track_get_raw(raw);
            snprintf(buf, size, "电磁 CH0:%u CH1:%u",
                     (unsigned int)raw[EM_CH_0], (unsigned int)raw[EM_CH_1]);
            break;

        case 5U:
            (void)em_track_get_raw(raw);
            snprintf(buf, size, "电磁 CH2:%u CH3:%u",
                     (unsigned int)raw[EM_CH_2], (unsigned int)raw[EM_CH_3]);
            break;

        case 6U: /* 电磁处理结果：横偏与有效性标志（采样链路 + 幅值判据，阈值在 app_params.c） */
        {
            unsigned int valid = 0U;

            screen_menu_format_fixed(v1, sizeof(v1), em_track_get_error(), 3U);
            if (em_track_is_valid())
            {
                valid = 1U;
            }
            snprintf(buf, size, "横偏:%s 有效:%u", v1, valid);
            break;
        }

        case 7U:
            snprintf(buf, size, "左键返回");
            break;

        default:
            buf[0] = '\0';
            break;
    }
}

static void screen_menu_draw_row(uint8_t row, char *buf, size_t size)
{
    const char *prefix = "   ";
    char value[16];

    if (screen_menu_current == SCREEN_MENU_PAGE_SENSOR)
    {
        screen_sensor_draw_row(row, buf, size);
        return;
    }

    if (row == screen_menu_cursor)
    {
        prefix = ">  ";
        if (screen_menu_edit)
        {
            prefix = ">> ";
        }
    }

    switch (screen_menu_current)
    {
        case SCREEN_MENU_PAGE_MAIN:
            if (row == 0U) snprintf(buf, size, "%s开始运行", prefix);
            else if (row == 1U) snprintf(buf, size, "%s模式选择", prefix);
            else if (row == 2U) snprintf(buf, size, "%s速度参数", prefix);
            else if (row == 3U) snprintf(buf, size, "%s转向环参数", prefix);
            else if (row == 4U) snprintf(buf, size, "%s传感器数据", prefix);
            else if (row == 5U) snprintf(buf, size, "%s系统/保存", prefix);
            else buf[0] = '\0';
            break;

        case SCREEN_MENU_PAGE_MODE:
            if (row == 0U) snprintf(buf, size, "%s遥控模式", prefix);
            else if (row == 1U) snprintf(buf, size, "%s定距跟随", prefix);
            else if (row == 2U) snprintf(buf, size, "%s返回", prefix);
            else buf[0] = '\0';
            break;

        case SCREEN_MENU_PAGE_SPEED:
            if (row == 0U)
            {
                screen_menu_format_fixed(value, sizeof(value), g_app_params.cruise_speed_mps, 2U);
                snprintf(buf, size, "%s直道:%sm/s", prefix, value);
            }
            else if (row == 1U)
            {
                screen_menu_format_fixed(value, sizeof(value), g_app_params.turn_speed_mps, 2U);
                snprintf(buf, size, "%s弯道:%sm/s", prefix, value);
            }
            else if (row == 2U) snprintf(buf, size, "%s返回", prefix);
            else buf[0] = '\0';
            break;

        case SCREEN_MENU_PAGE_STEER:
            if (row <= 3U)
            {
                /* 转向环四行参数名，下标与光标 0–3 对应 */
                static const char *const names[4] = {"转向KP", "转向KP2", "转向KD", "转向KD2"};
                float vals[4];

                vals[0] = g_app_params.steer_kp;
                vals[1] = g_app_params.steer_kp2;
                vals[2] = g_app_params.steer_kd;
                vals[3] = g_app_params.steer_kd2;
                screen_menu_format_fixed(value, sizeof(value), vals[row], 3U);
                snprintf(buf, size, "%s%s %s", prefix, names[row], value);
            }
            else if (row == 4U) snprintf(buf, size, "%s返回", prefix);
            else buf[0] = '\0';
            break;

        case SCREEN_MENU_PAGE_SYSTEM:
            if (row == 0U) snprintf(buf, size, "%s保存参数", prefix);
            else if (row == 1U) snprintf(buf, size, "%s恢复默认", prefix);
            else if (row == 2U) snprintf(buf, size, "%s返回", prefix);
            else if (row == 3U) snprintf(buf, size, "   %s", screen_menu_status);
            else buf[0] = '\0';
            break;

        default:
            buf[0] = '\0';
            break;
    }
}

static void screen_menu_draw(void)
{
    char buf[SCREEN_MENU_TEXT_SIZE];
    const uint16_t *labels;
    uint8_t i;

    if (screen_menu_current == SCREEN_MENU_PAGE_SENSOR)
    {
        labels = screen_sensor_labels;
    }
    else
    {
        labels = screen_menu_labels;
    }
    for (i = 0U; i < SCREEN_MENU_ROW_MAX; i++)
    {
        screen_menu_draw_row(i, buf, sizeof(buf));
        screen_check_ok(ips200pro_label_show_string(labels[i], buf));
    }
}

static void screen_menu_back_to_main(uint8_t parent_cursor)
{
    if (screen_menu_current == SCREEN_MENU_PAGE_SENSOR)
    {
        screen_check_ok(ips200pro_page_switch(screen_menu_page, PAGE_ANIM_OFF));
    }
    screen_menu_current = SCREEN_MENU_PAGE_MAIN;
    screen_menu_cursor = parent_cursor;
    screen_menu_edit = false;
    screen_menu_dirty = true;
}

static bool screen_menu_handle_key(uint8_t key_id)
{
    uint8_t count;

    /* 传感器数据页只读：左键返回主菜单，其余按键无效 */
    if (screen_menu_current == SCREEN_MENU_PAGE_SENSOR)
    {
        if (key_id == SCREEN_KEY_LEFT) screen_menu_back_to_main(4U);
        return false;
    }

    count = screen_menu_item_count();

    if (screen_menu_edit)
    {
        if (key_id == SCREEN_KEY_UP)
        {
            screen_menu_adjust(true);
            screen_menu_dirty = true;
        }
        else if (key_id == SCREEN_KEY_DOWN)
        {
            screen_menu_adjust(false);
            screen_menu_dirty = true;
        }
        else if (key_id == SCREEN_KEY_LEFT)
        {
            screen_menu_edit = false;
            screen_menu_dirty = true;
        }
        return false;
    }

    if (key_id == SCREEN_KEY_UP)
    {
        if (screen_menu_cursor == 0U)
        {
            screen_menu_cursor = (uint8_t)(count - 1U);
        }
        else
        {
            screen_menu_cursor = (uint8_t)(screen_menu_cursor - 1U);
        }
        screen_menu_dirty = true;
    }
    else if (key_id == SCREEN_KEY_DOWN)
    {
        screen_menu_cursor++;
        if (screen_menu_cursor >= count) screen_menu_cursor = 0U;
        screen_menu_dirty = true;
    }
    else if (key_id == SCREEN_KEY_LEFT)
    {
        if (screen_menu_current == SCREEN_MENU_PAGE_MODE) screen_menu_back_to_main(1U);
        else if (screen_menu_current == SCREEN_MENU_PAGE_SPEED) screen_menu_back_to_main(2U);
        else if (screen_menu_current == SCREEN_MENU_PAGE_STEER) screen_menu_back_to_main(3U);
        else if (screen_menu_current == SCREEN_MENU_PAGE_SYSTEM) screen_menu_back_to_main(5U);
    }
    else if (key_id == SCREEN_KEY_RIGHT)
    {
        if (screen_menu_current == SCREEN_MENU_PAGE_MAIN)
        {
            if (screen_menu_cursor == 0U)
            {
                screen_menu_choice = APP_MODE_TRACK; /* 开始运行：唯一进入循迹的入口 */
                return true;
            }
            else if (screen_menu_cursor == 1U) screen_menu_current = SCREEN_MENU_PAGE_MODE;
            else if (screen_menu_cursor == 2U) screen_menu_current = SCREEN_MENU_PAGE_SPEED;
            else if (screen_menu_cursor == 3U) screen_menu_current = SCREEN_MENU_PAGE_STEER;
            else if (screen_menu_cursor == 4U)
            {
                screen_menu_current = SCREEN_MENU_PAGE_SENSOR;
                screen_check_ok(ips200pro_page_switch(screen_sensor_page, PAGE_ANIM_OFF));
            }
            else screen_menu_current = SCREEN_MENU_PAGE_SYSTEM;
            screen_menu_cursor = 0U;
            screen_menu_edit = false;
            screen_menu_dirty = true;
        }
        else if (screen_menu_current == SCREEN_MENU_PAGE_MODE)
        {
            if (screen_menu_cursor == 0U)
            {
                screen_menu_choice = APP_MODE_REMOTE; /* 遥控模式（演示） */
                return true;
            }
            else if (screen_menu_cursor == 1U)
            {
                screen_menu_choice = APP_MODE_HOLD; /* 定距跟随（演示） */
                return true;
            }
            else
            {
                screen_menu_back_to_main(1U);
            }
        }
        else if (screen_menu_current == SCREEN_MENU_PAGE_SPEED)
        {
            if (screen_menu_cursor == 2U) screen_menu_back_to_main(2U);
            else
            {
                screen_menu_edit = true;
                screen_menu_dirty = true;
            }
        }
        else if (screen_menu_current == SCREEN_MENU_PAGE_STEER)
        {
            if (screen_menu_cursor == 4U) screen_menu_back_to_main(3U);
            else
            {
                screen_menu_edit = true;
                screen_menu_dirty = true;
            }
        }
        else if (screen_menu_current == SCREEN_MENU_PAGE_SYSTEM)
        {
            if (screen_menu_cursor == 0U)
            {
                if (app_params_save())
                {
                    snprintf(screen_menu_status, sizeof(screen_menu_status), "%s", "已保存到Flash");
                }
                else
                {
                    snprintf(screen_menu_status, sizeof(screen_menu_status), "%s",
                             "保存失败(日志满/写错)");
                }
                screen_menu_dirty = true;
            }
            else if (screen_menu_cursor == 1U)
            {
                app_params_restore_defaults();
                snprintf(screen_menu_status, sizeof(screen_menu_status), "%s", "已恢复默认(未保存)");
                screen_menu_dirty = true;
            }
            else if (screen_menu_cursor == 2U)
            {
                screen_menu_back_to_main(5U);
            }
        }
    }
    return false;
}

static bool screen_menu_create(void)
{
    uint8_t i;

    /* 页面/标签只首次创建，后续复用；重进菜单只需切回参数页 */
    if (screen_menu_page != 0U)
    {
        return ips200pro_page_switch(screen_menu_page, PAGE_ANIM_OFF);
    }

    screen_menu_page = ips200pro_page_create("参数设置");
    if (screen_menu_page == 0U) return false;

    for (i = 0U; i < SCREEN_MENU_ROW_MAX; i++)
    {
        screen_menu_labels[i] = screen_create_label(i);
        if (screen_menu_labels[i] == 0U) return false;
    }

    screen_sensor_page = ips200pro_page_create("传感器数据");
    if (screen_sensor_page == 0U) return false;
    for (i = 0U; i < SCREEN_MENU_ROW_MAX; i++)
    {
        screen_sensor_labels[i] = screen_create_label(i);
        if (screen_sensor_labels[i] == 0U) return false;
    }

    /* page_create 带标题时会切到新页，建完传感器页后切回参数设置页 */
    return ips200pro_page_switch(screen_menu_page, PAGE_ANIM_OFF);
}

AppMode screen_menu(void)
{
    uint8_t prev_pressed;
    uint8_t i;
    uint32_t sensor_tick = 0U;

    /* 点亮背光并复用/创建页面（默认进主菜单） */
    screen_check_ok(ips200pro_set_backlight(SCREEN_BACKLIGHT));
    if (!screen_menu_create()) Error_Handler();

    screen_menu_current = SCREEN_MENU_PAGE_MAIN;
    screen_menu_cursor = 0U;
    screen_menu_edit = false;
    screen_menu_status[0] = '\0';
    screen_menu_dirty = true;
    screen_menu_choice = APP_MODE_IDLE;

    /* 进入菜单时已按住的键先记为按下态：须松开重按才触发，避免启动/回菜单时误选 */
    key_read();
    prev_pressed = screen_keys_pressed();

    while (1)
    {
        uint8_t pressed;
        uint8_t changed;
        AppMode radio_mode;

        /* 菜单阻塞期间也响应遥控器模式请求（只接受遥控/定距跟随） */
        radio_mode = app_menu_poll();
        if (radio_mode != APP_MODE_IDLE)
        {
            screen_menu_choice = radio_mode;
            goto menu_exit;
        }

        key_read();
        pressed = screen_keys_pressed();
        changed = (uint8_t)(pressed & (uint8_t)~prev_pressed);
        prev_pressed = pressed;

        for (i = 0U; i < KEY_COUNT; i++)
        {
            if ((changed & (uint8_t)(1U << i)) != 0U)
            {
                if (screen_menu_handle_key(i)) goto menu_exit;
            }
        }

        if (screen_menu_current == SCREEN_MENU_PAGE_SENSOR)
        {
            /* 采样由 TIM6 持续更新，本页只每 100 ms 重绘 */
            if (screen_menu_dirty ||
                ((HAL_GetTick() - sensor_tick) >= SCREEN_SENSOR_REFRESH_MS))
            {
                screen_menu_draw();
                screen_menu_dirty = false;
                sensor_tick = HAL_GetTick();
            }
        }
        else if (screen_menu_dirty)
        {
            screen_menu_draw();
            screen_menu_dirty = false;
        }
        HAL_Delay(KEY_SCAN_PERIOD_MS);
    }

menu_exit:
    /* 背光与页面切换由 app 按选定模式调 screen_mode_enter 处理（循迹关屏、演示模式保留显示） */
    for (i = 0U; i < KEY_COUNT; i++)
    {
        key[i].single_flag = false;
        key[i].double_flag = false;
        key[i].long_flag = false;
    }
    return screen_menu_choice;
}

/* ======================== 演示模式运行页（遥控/定距跟随） ======================== */

static bool screen_run_create(void)
{
    uint8_t i;

    if (screen_run_page != 0U)
    {
        return ips200pro_page_switch(screen_run_page, PAGE_ANIM_OFF);
    }

    screen_run_page = ips200pro_page_create("演示模式");
    if (screen_run_page == 0U) return false;
    for (i = 0U; i < SCREEN_RUN_LINE_COUNT; i++)
    {
        screen_run_labels[i] = screen_create_label(i);
        if (screen_run_labels[i] == 0U) return false;
    }
    return true;
}

bool screen_mode_enter(AppMode mode)
{
    if (mode == APP_MODE_TRACK)
    {
        /* 循迹模式运行中屏幕一定关闭（发车关屏语义）；演示模式保留显示并切到运行页 */
        return ips200pro_set_backlight(SCREEN_BACKLIGHT_OFF);
    }
    if (!screen_run_create()) return false;
    return ips200pro_set_backlight(SCREEN_BACKLIGHT);
}

bool screen_run_show(const char lines[SCREEN_RUN_LINE_COUNT][SCREEN_RUN_LINE_SIZE])
{
    uint8_t i;

    if (screen_run_page == 0U) return false;
    for (i = 0U; i < SCREEN_RUN_LINE_COUNT; i++)
    {
        if (!ips200pro_label_show_string(screen_run_labels[i], lines[i])) return false;
    }
    return true;
}
