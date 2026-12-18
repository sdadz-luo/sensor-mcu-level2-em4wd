/**
  * @file    screen.c
  * @brief   屏幕：IPS200PRO 自检/状态页 + 上电阻塞式极简参数菜单
  *          （直道/弯道速度与转向环 KP/KP2/KD/KD2，可保存到内部 Flash 日志）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 自检界面布局：竖屏下 x=8、宽 224 可安全放在 240 像素宽内 */
#define SCREEN_BACKLIGHT      100U
#define SCREEN_TITLE_THICKNESS 30U
#define SCREEN_LABEL_X        8
#define SCREEN_LABEL_WIDTH    224U
#define SCREEN_LABEL_HEIGHT   24U
#define SCREEN_LABEL_FIRST_Y  44
#define SCREEN_LABEL_ROW_STEP 30
#define SCREEN_COLOR_OK       0x07E0U /* RGB565 绿色，验证 set_color 接口 */

/* 参数菜单配置：步长与范围（按知识库极简菜单方式集中定义） */
#define SCREEN_MENU_ROW_MAX          8U
#define SCREEN_MENU_TEXT_SIZE        48U
#define SCREEN_MENU_STATUS_SIZE      32U
#define SCREEN_MENU_STEP_SPEED_MPS   0.05f
#define SCREEN_MENU_STEP_STEER_KP    0.01f
#define SCREEN_MENU_STEP_STEER_KP2   0.01f
#define SCREEN_MENU_STEP_STEER_KD    0.01f
#define SCREEN_MENU_STEP_STEER_KD2   0.001f
#define SCREEN_MENU_CRUISE_MAX_MPS   1.63f
#define SCREEN_MENU_TURN_MAX_MPS     1.30f
#define SCREEN_MENU_STEER_GAIN_MIN   (-10.0f)
#define SCREEN_MENU_STEER_GAIN_MAX   10.0f

/* 按键索引与 key.c 一致（0 上、1 下、2 左、3 右） */
#define SCREEN_KEY_UP    0U
#define SCREEN_KEY_DOWN  1U
#define SCREEN_KEY_LEFT  2U
#define SCREEN_KEY_RIGHT 3U

typedef enum
{
    SCREEN_MENU_PAGE_MAIN = 0,
    SCREEN_MENU_PAGE_SPEED,
    SCREEN_MENU_PAGE_STEER,
    SCREEN_MENU_PAGE_SYSTEM
} ScreenMenuPage;

static bool screen_ready = false;
static uint16_t screen_page_main = 0U;
static uint16_t screen_label_status = 0U;
static uint16_t screen_label_cn = 0U;
static uint16_t screen_label_refresh = 0U;
static uint16_t screen_label_uptime = 0U;
static uint32_t screen_refresh_count = 0U;

static uint16_t screen_menu_labels[SCREEN_MENU_ROW_MAX];
static ScreenMenuPage screen_menu_current;
static uint8_t screen_menu_cursor;
static bool screen_menu_edit;
static bool screen_menu_dirty;
static char screen_menu_status[SCREEN_MENU_STATUS_SIZE];

/* 按行号创建标签（row 从 0 开始） */
static uint16_t screen_create_label(uint8_t row)
{
    int16_t y = (int16_t)(SCREEN_LABEL_FIRST_Y + (int16_t)row * SCREEN_LABEL_ROW_STEP);
    return ips200pro_label_create(SCREEN_LABEL_X, y, SCREEN_LABEL_WIDTH, SCREEN_LABEL_HEIGHT);
}

void screen_init(void)
{
    screen_ready = false;

    if (!ips200pro_set_direction(IPS200PRO_PORTRAIT))
    {
        return;
    }
    if (!ips200pro_set_backlight(SCREEN_BACKLIGHT))
    {
        return;
    }
    if (!ips200pro_page_set_title_position_width(IPS200PRO_TITLE_TOP, SCREEN_TITLE_THICKNESS))
    {
        return;
    }
    screen_page_main = ips200pro_page_create("IPS200PRO 自检");
    if (screen_page_main == 0U)
    {
        return;
    }

    screen_label_status = screen_create_label(0U);
    screen_label_cn = screen_create_label(1U);
    screen_label_refresh = screen_create_label(2U);
    screen_label_uptime = screen_create_label(3U);
    if ((screen_label_status == 0U) || (screen_label_cn == 0U) ||
        (screen_label_refresh == 0U) || (screen_label_uptime == 0U))
    {
        return;
    }

    if (!ips200pro_set_color(screen_label_status, COLOR_FOREGROUND, SCREEN_COLOR_OK))
    {
        return;
    }
    if (!ips200pro_label_show_string(screen_label_status, "驱动自检 OK"))
    {
        return;
    }
    if (!ips200pro_label_show_string(screen_label_cn, "中文显示：速度 / 电磁 / 模式"))
    {
        return;
    }

    screen_refresh_count = 0U;
    screen_ready = true;
    screen_update();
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
        case SCREEN_MENU_PAGE_MAIN: return 4U;   /* 开始运行/速度参数/转向环/系统 */
        case SCREEN_MENU_PAGE_SPEED: return 3U;  /* 直道速度/弯道速度/返回 */
        case SCREEN_MENU_PAGE_STEER: return 5U;  /* KP/KP2/KD/KD2/返回 */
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

static void screen_menu_draw_row(uint8_t row, char *buf, size_t size)
{
    const char *prefix = "   ";
    char value[16];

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
            else if (row == 3U) snprintf(buf, size, "%s系统/保存", prefix);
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
    uint8_t i;

    for (i = 0U; i < SCREEN_MENU_ROW_MAX; i++)
    {
        screen_menu_draw_row(i, buf, sizeof(buf));
        (void)ips200pro_label_show_string(screen_menu_labels[i], buf);
    }
}

static void screen_menu_back_to_main(uint8_t parent_cursor)
{
    screen_menu_current = SCREEN_MENU_PAGE_MAIN;
    screen_menu_cursor = parent_cursor;
    screen_menu_edit = false;
    screen_menu_dirty = true;
}

static bool screen_menu_handle_key(uint8_t key_id)
{
    uint8_t count = screen_menu_item_count();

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
        else if (screen_menu_current == SCREEN_MENU_PAGE_SYSTEM) screen_menu_back_to_main(3U);
    }
    else if (key_id == SCREEN_KEY_RIGHT)
    {
        if (screen_menu_current == SCREEN_MENU_PAGE_MAIN)
        {
            if (screen_menu_cursor == 0U) return true; /* 开始运行：退出菜单 */
            if (screen_menu_cursor == 1U) screen_menu_current = SCREEN_MENU_PAGE_SPEED;
            else if (screen_menu_cursor == 2U) screen_menu_current = SCREEN_MENU_PAGE_STEER;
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
                screen_menu_back_to_main(3U);
            }
        }
    }
    return false;
}

static bool screen_menu_create(void)
{
    uint8_t i;
    uint16_t page_id;

    page_id = ips200pro_page_create("参数设置");
    if (page_id == 0U) return false;

    for (i = 0U; i < SCREEN_MENU_ROW_MAX; i++)
    {
        screen_menu_labels[i] = screen_create_label(i);
        if (screen_menu_labels[i] == 0U) return false;
    }
    return true;
}

void screen_menu(void)
{
    uint8_t prev_pressed = 0U;
    uint8_t i;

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

        if (screen_menu_dirty)
        {
            screen_menu_draw();
            screen_menu_dirty = false;
        }
        HAL_Delay(KEY_SCAN_PERIOD_MS);
    }

menu_exit:
    (void)ips200pro_page_switch(screen_page_main, PAGE_ANIM_OFF);
    for (i = 0U; i < KEY_COUNT; i++)
    {
        key[i].single_flag = false;
        key[i].double_flag = false;
        key[i].long_flag = false;
    }
}
