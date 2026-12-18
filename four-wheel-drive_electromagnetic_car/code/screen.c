/**
  * @file    screen.c
  * @brief   屏幕：IPS200PRO 自检/状态页 + 主循环阻塞式极简参数菜单
  *          （直道/弯道速度与转向环 KP/KP2/KD/KD2，可保存到内部 Flash 日志；
  *          传感器数据只读页显示编码器与电磁的原始/处理值）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 自检界面布局：竖屏下 x=8、宽 224 可安全放在 240 像素宽内 */
#define SCREEN_BACKLIGHT       100U  /* 背光亮度（1~255） */
#define SCREEN_TITLE_THICKNESS 30U   /* 页面标题栏厚度（像素） */
#define SCREEN_LABEL_X         8     /* 标签左边距（像素） */
#define SCREEN_LABEL_WIDTH     224U  /* 标签宽度（像素）：240 宽内左右各留 8 */
#define SCREEN_LABEL_HEIGHT    24U   /* 标签高度（像素） */
#define SCREEN_LABEL_FIRST_Y   44    /* 首行标签 y 坐标，避开顶部标题栏 */
#define SCREEN_LABEL_ROW_STEP  30    /* 相邻行标签的 y 间距（像素） */
#define SCREEN_COLOR_OK        0x07E0U /* RGB565 绿色，验证 set_color 接口 */

/* 参数菜单配置：步长与范围（按知识库极简菜单方式集中定义） */
#define SCREEN_MENU_ROW_MAX          8U     /* 菜单显示行数上限（标签创建与刷新循环上限） */
#define SCREEN_MENU_TEXT_SIZE        48U    /* 单行文本缓冲大小（字节） */
#define SCREEN_MENU_STATUS_SIZE      32U    /* 系统页状态提示文本缓冲大小（字节） */
#define SCREEN_MENU_STEP_SPEED_MPS   0.05f  /* 速度调节步长（m/s） */
#define SCREEN_MENU_STEP_STEER_KP    0.01f  /* 转向 KP 调节步长 */
#define SCREEN_MENU_STEP_STEER_KP2   0.01f  /* 转向 KP2 调节步长 */
#define SCREEN_MENU_STEP_STEER_KD    0.01f  /* 转向 KD 调节步长 */
#define SCREEN_MENU_STEP_STEER_KD2   0.001f /* 转向 KD2 调节步长（陀螺仪阻尼项量级小） */
#define SCREEN_MENU_CRUISE_MAX_MPS   1.63f  /* 直道速度上限：空载 366 rpm ≈ 1.63 m/s */
#define SCREEN_MENU_TURN_MAX_MPS     1.30f  /* 弯道速度上限：额定 293 rpm ≈ 1.30 m/s */
#define SCREEN_MENU_STEER_GAIN_MIN   (-10.0f) /* 转向增益下限（负值用于装车标定符号） */
#define SCREEN_MENU_STEER_GAIN_MAX   10.0f    /* 转向增益上限 */
#define SCREEN_SENSOR_REFRESH_MS     100U     /* 传感器数据页刷新周期（ms） */

/* 按键索引与 key.c 一致（0 上、1 下、2 左、3 右） */
#define SCREEN_KEY_UP    0U
#define SCREEN_KEY_DOWN  1U
#define SCREEN_KEY_LEFT  2U
#define SCREEN_KEY_RIGHT 3U

/* 菜单当前页面 */
typedef enum
{
    SCREEN_MENU_PAGE_MAIN = 0, /* 主菜单：开始运行 / 速度参数 / 转向环参数 / 传感器数据 / 系统 */
    SCREEN_MENU_PAGE_SPEED,    /* 速度参数页：直道速度 / 弯道速度 */
    SCREEN_MENU_PAGE_STEER,    /* 转向环参数页：KP / KP2 / KD / KD2 */
    SCREEN_MENU_PAGE_SENSOR,   /* 传感器数据页：编码器与电磁原始/处理值（只读） */
    SCREEN_MENU_PAGE_SYSTEM    /* 系统页：保存参数 / 恢复默认 */
} ScreenMenuPage;

static bool screen_ready = false;           /* 屏幕初始化及发送链路正常；发送失败后置 false 停止刷新 */
static uint16_t screen_page_main = 0U;      /* 自检/状态主页 ID */
static uint16_t screen_label_status = 0U;   /* 驱动自检结果标签 ID */
static uint16_t screen_label_cn = 0U;       /* 中文显示测试标签 ID */
static uint16_t screen_label_refresh = 0U;  /* 刷新计数标签 ID */
static uint16_t screen_label_uptime = 0U;   /* 运行时间标签 ID */
static uint32_t screen_refresh_count = 0U;  /* 屏幕刷新次数 */

static uint16_t screen_menu_page = 0U;     /* 参数设置页 ID */
static uint16_t screen_sensor_page = 0U;   /* 传感器数据页 ID */
static uint16_t screen_menu_labels[SCREEN_MENU_ROW_MAX];   /* 参数设置页行标签 ID 数组，下标即行号 */
static uint16_t screen_sensor_labels[SCREEN_MENU_ROW_MAX]; /* 传感器数据页行标签 ID 数组，下标即行号 */
static ScreenMenuPage screen_menu_current; /* 当前菜单页面 */
static uint8_t screen_menu_cursor;         /* 当前选中行号 */
static bool screen_menu_edit;              /* true 表示处于参数编辑态（上/下调整、左退出） */
static bool screen_menu_dirty;             /* 需要重绘菜单：状态变化后置位，绘制后清零 */
static char screen_menu_status[SCREEN_MENU_STATUS_SIZE]; /* 系统页状态提示（保存/恢复结果） */

/* 按行号创建标签（row 从 0 开始） */
static uint16_t screen_create_label(uint8_t row)
{
    int16_t y = (int16_t)(SCREEN_LABEL_FIRST_Y + (int16_t)row * SCREEN_LABEL_ROW_STEP);
    return ips200pro_label_create(SCREEN_LABEL_X, y, SCREEN_LABEL_WIDTH, SCREEN_LABEL_HEIGHT);
}

bool screen_init(void)
{
    screen_ready = false;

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
    screen_page_main = ips200pro_page_create("IPS200PRO 自检");
    if (screen_page_main == 0U)
    {
        return false;
    }

    screen_label_status = screen_create_label(0U);
    screen_label_cn = screen_create_label(1U);
    screen_label_refresh = screen_create_label(2U);
    screen_label_uptime = screen_create_label(3U);
    if ((screen_label_status == 0U) || (screen_label_cn == 0U) ||
        (screen_label_refresh == 0U) || (screen_label_uptime == 0U))
    {
        return false;
    }

    if (!ips200pro_set_color(screen_label_status, COLOR_FOREGROUND, SCREEN_COLOR_OK))
    {
        return false;
    }
    if (!ips200pro_label_show_string(screen_label_status, "驱动自检 OK"))
    {
        return false;
    }
    if (!ips200pro_label_show_string(screen_label_cn, "中文显示：速度 / 电磁 / 模式"))
    {
        return false;
    }

    screen_refresh_count = 0U;
    screen_ready = true;
    screen_update();
    return screen_ready;
}

bool screen_is_ready(void)
{
    return screen_ready;
}

void screen_update(void)
{
    if (!screen_ready)
    {
        return;
    }

    screen_refresh_count++;
    bool ok = ips200pro_label_printf(screen_label_refresh, "刷新计数: %lu",
                                     (unsigned long)screen_refresh_count);
    if (ok)
    {
        ok = ips200pro_label_printf(screen_label_uptime, "运行时间: %lu ms",
                                    (unsigned long)HAL_GetTick());
    }
    if (!ok)
    {
        /* 发送失败后停止刷新，避免主循环每 50 ms 重复阻塞在无效的 SPI 发送上 */
        screen_ready = false;
    }
}

/* ======================== 参数菜单 ======================== */

static uint8_t screen_menu_item_count(void)
{
    switch (screen_menu_current)
    {
        case SCREEN_MENU_PAGE_MAIN: return 5U;   /* 开始运行/速度参数/转向环参数/传感器数据/系统 */
        case SCREEN_MENU_PAGE_SPEED: return 3U;  /* 直道速度/弯道速度/返回 */
        case SCREEN_MENU_PAGE_STEER: return 5U;  /* KP/KP2/KD/KD2/返回 */
        case SCREEN_MENU_PAGE_SENSOR: return 0U; /* 只读页：左键返回，不使用光标 */
        case SCREEN_MENU_PAGE_SYSTEM: return 3U; /* 保存参数/恢复默认/返回 */
        default: return 0U;
    }
}

static float screen_menu_clamp(float value, float min, float max)
{
    if (value < min) return min;
    if (value > max) return max;
    return value;
}

/* 浮点按定点整数格式化显示，避免引入浮点 printf */
static void screen_menu_format_fixed(char *dst, size_t size, float value, uint8_t decimals)
{
    uint32_t scale = (decimals == 3U) ? 1000U : 100U;
    float scaled = value * (float)scale;
    int32_t rounded = (int32_t)(scaled + ((scaled >= 0.0f) ? 0.5f : -0.5f));
    uint32_t magnitude = (rounded < 0) ? (uint32_t)(-rounded) : (uint32_t)rounded;
    uint32_t whole = magnitude / scale;
    uint32_t frac = magnitude % scale;
    const char *sign = (rounded < 0) ? "-" : "";

    if (decimals == 3U)
    {
        snprintf(dst, size, "%s%lu.%03lu", sign, (unsigned long)whole, (unsigned long)frac);
    }
    else
    {
        snprintf(dst, size, "%s%lu.%02lu", sign, (unsigned long)whole, (unsigned long)frac);
    }
}

static void screen_menu_adjust(bool increase)
{
    float delta_speed = increase ? SCREEN_MENU_STEP_SPEED_MPS : -SCREEN_MENU_STEP_SPEED_MPS;
    float delta_kp = increase ? SCREEN_MENU_STEP_STEER_KP : -SCREEN_MENU_STEP_STEER_KP;
    float delta_kp2 = increase ? SCREEN_MENU_STEP_STEER_KP2 : -SCREEN_MENU_STEP_STEER_KP2;
    float delta_kd = increase ? SCREEN_MENU_STEP_STEER_KD : -SCREEN_MENU_STEP_STEER_KD;
    float delta_kd2 = increase ? SCREEN_MENU_STEP_STEER_KD2 : -SCREEN_MENU_STEP_STEER_KD2;

    if (screen_menu_current == SCREEN_MENU_PAGE_SPEED)
    {
        if (screen_menu_cursor == 0U)
        {
            g_app_params.cruise_speed_mps = screen_menu_clamp(
                g_app_params.cruise_speed_mps + delta_speed, 0.0f, SCREEN_MENU_CRUISE_MAX_MPS);
        }
        else if (screen_menu_cursor == 1U)
        {
            g_app_params.turn_speed_mps = screen_menu_clamp(
                g_app_params.turn_speed_mps + delta_speed, 0.0f, SCREEN_MENU_TURN_MAX_MPS);
        }
    }
    else if (screen_menu_current == SCREEN_MENU_PAGE_STEER)
    {
        switch (screen_menu_cursor)
        {
            case 0U:
                g_app_params.steer_kp = screen_menu_clamp(
                    g_app_params.steer_kp + delta_kp,
                    SCREEN_MENU_STEER_GAIN_MIN, SCREEN_MENU_STEER_GAIN_MAX);
                break;
            case 1U:
                g_app_params.steer_kp2 = screen_menu_clamp(
                    g_app_params.steer_kp2 + delta_kp2,
                    SCREEN_MENU_STEER_GAIN_MIN, SCREEN_MENU_STEER_GAIN_MAX);
                break;
            case 2U:
                g_app_params.steer_kd = screen_menu_clamp(
                    g_app_params.steer_kd + delta_kd,
                    SCREEN_MENU_STEER_GAIN_MIN, SCREEN_MENU_STEER_GAIN_MAX);
                break;
            case 3U:
                g_app_params.steer_kd2 = screen_menu_clamp(
                    g_app_params.steer_kd2 + delta_kd2,
                    SCREEN_MENU_STEER_GAIN_MIN, SCREEN_MENU_STEER_GAIN_MAX);
                break;
            default:
                break;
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

        case 2U: /* 编码器处理后数据：按 5 ms 原始计数换算速度 m/s */
            fl = encoder_get_delta(ENCODER_FL);
            fr = encoder_get_delta(ENCODER_FR);
            screen_menu_format_fixed(v1, sizeof(v1), (float)fl / CTRL_COUNTS_PER_MPS, 2U);
            screen_menu_format_fixed(v2, sizeof(v2), (float)fr / CTRL_COUNTS_PER_MPS, 2U);
            snprintf(buf, size, "速度(m/s) FL:%s FR:%s", v1, v2);
            break;

        case 3U:
            bl = encoder_get_delta(ENCODER_BL);
            br = encoder_get_delta(ENCODER_BR);
            screen_menu_format_fixed(v1, sizeof(v1), (float)bl / CTRL_COUNTS_PER_MPS, 2U);
            screen_menu_format_fixed(v2, sizeof(v2), (float)br / CTRL_COUNTS_PER_MPS, 2U);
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

        case 6U: /* 电磁处理结果：归一化横偏与采样有效标志 */
            screen_menu_format_fixed(v1, sizeof(v1), em_track_get_error(), 3U);
            snprintf(buf, size, "横偏:%s 有效:%u", v1,
                     (unsigned int)(em_track_is_valid() ? 1U : 0U));
            break;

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
        prefix = screen_menu_edit ? ">> " : ">  ";
    }

    switch (screen_menu_current)
    {
        case SCREEN_MENU_PAGE_MAIN:
            if (row == 0U) snprintf(buf, size, "%s开始运行", prefix);
            else if (row == 1U) snprintf(buf, size, "%s速度参数", prefix);
            else if (row == 2U) snprintf(buf, size, "%s转向环参数", prefix);
            else if (row == 3U) snprintf(buf, size, "%s传感器数据", prefix);
            else if (row == 4U) snprintf(buf, size, "%s系统/保存", prefix);
            else buf[0] = '\0';
            break;

        case SCREEN_MENU_PAGE_SPEED:
            if (row == 0U)
            {
                screen_menu_format_fixed(value, sizeof(value), g_app_params.cruise_speed_mps, 2U);
                snprintf(buf, size, "%s直道速度 %s m/s", prefix, value);
            }
            else if (row == 1U)
            {
                screen_menu_format_fixed(value, sizeof(value), g_app_params.turn_speed_mps, 2U);
                snprintf(buf, size, "%s弯道速度 %s m/s", prefix, value);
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

    labels = (screen_menu_current == SCREEN_MENU_PAGE_SENSOR)
                 ? screen_sensor_labels
                 : screen_menu_labels;
    for (i = 0U; i < SCREEN_MENU_ROW_MAX; i++)
    {
        screen_menu_draw_row(i, buf, sizeof(buf));
        (void)ips200pro_label_show_string(labels[i], buf);
    }
}

static void screen_menu_back_to_main(uint8_t parent_cursor)
{
    if (screen_menu_current == SCREEN_MENU_PAGE_SENSOR)
    {
        (void)ips200pro_page_switch(screen_menu_page, PAGE_ANIM_OFF);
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
        if (key_id == SCREEN_KEY_LEFT) screen_menu_back_to_main(3U);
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
        screen_menu_cursor = (screen_menu_cursor == 0U) ? (uint8_t)(count - 1U)
                                                        : (uint8_t)(screen_menu_cursor - 1U);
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
        if (screen_menu_current == SCREEN_MENU_PAGE_SPEED) screen_menu_back_to_main(1U);
        else if (screen_menu_current == SCREEN_MENU_PAGE_STEER) screen_menu_back_to_main(2U);
        else if (screen_menu_current == SCREEN_MENU_PAGE_SYSTEM) screen_menu_back_to_main(4U);
    }
    else if (key_id == SCREEN_KEY_RIGHT)
    {
        if (screen_menu_current == SCREEN_MENU_PAGE_MAIN)
        {
            if (screen_menu_cursor == 0U) return true; /* 开始运行：退出菜单 */
            if (screen_menu_cursor == 1U) screen_menu_current = SCREEN_MENU_PAGE_SPEED;
            else if (screen_menu_cursor == 2U) screen_menu_current = SCREEN_MENU_PAGE_STEER;
            else if (screen_menu_cursor == 3U)
            {
                screen_menu_current = SCREEN_MENU_PAGE_SENSOR;
                (void)ips200pro_page_switch(screen_sensor_page, PAGE_ANIM_OFF);
            }
            else screen_menu_current = SCREEN_MENU_PAGE_SYSTEM;
            screen_menu_cursor = 0U;
            screen_menu_edit = false;
            screen_menu_dirty = true;
        }
        else if (screen_menu_current == SCREEN_MENU_PAGE_SPEED)
        {
            if (screen_menu_cursor == 2U) screen_menu_back_to_main(1U);
            else
            {
                screen_menu_edit = true;
                screen_menu_dirty = true;
            }
        }
        else if (screen_menu_current == SCREEN_MENU_PAGE_STEER)
        {
            if (screen_menu_cursor == 4U) screen_menu_back_to_main(2U);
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
                bool saved = app_params_save();
                snprintf(screen_menu_status, sizeof(screen_menu_status), "%s",
                         saved ? "已保存到Flash" : "保存失败(日志满/写错)");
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
                screen_menu_back_to_main(4U);
            }
        }
    }
    return false;
}

static bool screen_menu_create(void)
{
    uint8_t i;

    /* 页面与标签只在首次进入时创建；上电菜单退出后再次进入直接复用，避免耗尽屏内组件上限 */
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

void screen_menu(void)
{
    uint8_t prev_pressed = 0U;
    uint8_t i;
    uint32_t sensor_tick = 0U;

    if (!screen_ready) return;
    if (!screen_menu_create()) return;

    screen_menu_current = SCREEN_MENU_PAGE_MAIN;
    screen_menu_cursor = 0U;
    screen_menu_edit = false;
    screen_menu_status[0] = '\0';
    screen_menu_dirty = true;

    while (1)
    {
        uint8_t pressed = 0U;
        uint8_t changed;

        key_read();
        for (i = 0U; i < KEY_COUNT; i++)
        {
            if (!key[i].key_sta) pressed |= (uint8_t)(1U << i);
        }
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
            /* 菜单只在主循环中运行（TIM6 已启动）：采样由 TIM6 中断持续更新，本页仅周期刷新显示 */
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
    /* 菜单均由停车锁存进入（上电初始或串口 stop）：选“开始运行”退出时解除停车并恢复控制/PWM */
    ctrl_release_stop();
    (void)ips200pro_page_switch(screen_page_main, PAGE_ANIM_OFF);
    for (i = 0U; i < KEY_COUNT; i++)
    {
        key[i].single_flag = false;
        key[i].double_flag = false;
        key[i].long_flag = false;
    }
}
