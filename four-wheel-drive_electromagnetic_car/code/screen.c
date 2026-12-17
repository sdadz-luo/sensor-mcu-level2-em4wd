/**
  * @file    screen.c
  * @brief   屏幕显示：IPS200PRO 最小自检界面（标题 + 中文/时间/刷新计数，20 Hz 刷新）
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

static bool screen_ready = false;
static uint16_t screen_label_status = 0U;
static uint16_t screen_label_cn = 0U;
static uint16_t screen_label_refresh = 0U;
static uint16_t screen_label_uptime = 0U;
static uint32_t screen_refresh_count = 0U;

/* 按行号创建自检标签（row 从 0 开始） */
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
    if (ips200pro_page_create("IPS200PRO 自检") == 0U)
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
