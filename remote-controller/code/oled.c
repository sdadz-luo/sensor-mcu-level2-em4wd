/**
  * @file    oled.c
  * @brief   SSD1306 128x64 OLED I2C 驱动：初始化、帧缓冲绘制、按页发送
  *          HAL I2C 阻塞收发（超时 100 ms），只在主循环调用，不得在中断内调用
  * @author  sdadz-luo
  */

#include "headline.h"

#define OLED_I2C_TIMEOUT_MS 100U          /* 单次 I2C 传输超时（整页 129 字节约 3 ms） */
#define OLED_CTRL_CMD       0x00U         /* 控制字节：Co=0、D/C#=0（后续为命令流） */
#define OLED_CTRL_DATA      0x40U         /* 控制字节：Co=0、D/C#=1（后续为数据流） */

/* 帧缓冲：按 SSD1306 页格式存放，每字节 8 行（bit0 为页内最上像素） */
static uint8_t s_oled_buf[OLED_PAGE_COUNT][OLED_WIDTH];

/* 发送“控制字节 + 数据流”；length 不超过一页 128 字节（129 字节一条 I2C 消息） */
static bool oled_write(uint8_t control, const uint8_t *data, uint16_t length)
{
    uint8_t buf[OLED_WIDTH + 1U];

    if (length > OLED_WIDTH) return false;
    if ((length > 0U) && (data == NULL)) return false;

    buf[0] = control;
    if (length > 0U)
    {
        memcpy(&buf[1], data, length);
    }
    return HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDRESS, buf, (uint16_t)(length + 1U),
                                   OLED_I2C_TIMEOUT_MS) == HAL_OK;
}

bool oled_init(void)
{
    /* SSD1306 128x64 上电初始化序列（页寻址模式） */
    static const uint8_t s_init_cmds[] = {
        0xAEU,               /* 显示关 */
        0xD5U, 0x80U,        /* 显示时钟分频 */
        0xA8U, 0x3FU,        /* 复用率 1/64 */
        0xD3U, 0x00U,        /* 显示偏移 0 */
        0x40U,               /* 起始行 0 */
        0x8DU, 0x14U,        /* 电荷泵开 */
        0x20U, 0x02U,        /* 页寻址模式 */
        OLED_SEG_REMAP_CMD,  /* 段重映射 */
        OLED_COM_SCAN_CMD,   /* COM 扫描方向 */
        0xDAU, 0x12U,        /* COM 引脚硬件配置 */
        0x81U, 0xCFU,        /* 对比度 */
        0xD9U, 0xF1U,        /* 预充电周期 */
        0xDBU, 0x40U,        /* VCOMH 电压 */
        0xA4U,               /* 按 RAM 内容显示（非全亮） */
        0xA6U,               /* 正常显示（非反色） */
        0xAFU                /* 显示开 */
    };
    uint8_t page;

    if (!oled_write(OLED_CTRL_CMD, s_init_cmds, (uint16_t)sizeof(s_init_cmds))) return false;

    oled_clear();
    for (page = 0U; page < OLED_PAGE_COUNT; page++)
    {
        if (!oled_send_page(page)) return false;
    }
    return true;
}

void oled_clear(void)
{
    memset(s_oled_buf, 0, sizeof(s_oled_buf));
}

/* 在帧缓冲点亮一个像素（越界忽略） */
static void oled_plot_pixel(uint16_t x, uint16_t y)
{
    if ((x >= OLED_WIDTH) || (y >= OLED_HEIGHT)) return;
    s_oled_buf[y / 8U][x] |= (uint8_t)(1U << (y % 8U));
}

/* 用 12 行位图绘制字符：每行 bit (width-1-x) 对应第 x 列 */
static void oled_draw_glyph(uint16_t x, uint16_t y, const uint16_t *rows, uint8_t width)
{
    uint8_t r;
    uint8_t c;

    for (r = 0U; r < OLED_FONT_HEIGHT; r++)
    {
        for (c = 0U; c < width; c++)
        {
            if ((rows[r] & (uint16_t)(1U << (width - 1U - c))) != 0U)
            {
                oled_plot_pixel((uint16_t)(x + c), (uint16_t)(y + r));
            }
        }
    }
}

/* 解码 UTF-8 单字符：返回 Unicode 码点，advance 写占用字节数；
   非法/截断序列返回 0xFFFFFFFF 并只前进 1 字节重新同步（读取不越过 NUL） */
static uint32_t oled_utf8_decode(const uint8_t *p, uint8_t *advance)
{
    uint32_t cp;
    uint8_t extra;
    uint8_t i;

    if (p[0] < 0x80U)
    {
        *advance = 1U;
        return (uint32_t)p[0];
    }
    if ((p[0] & 0xE0U) == 0xC0U)
    {
        cp = (uint32_t)(p[0] & 0x1FU);
        extra = 1U;
    }
    else if ((p[0] & 0xF0U) == 0xE0U)
    {
        cp = (uint32_t)(p[0] & 0x0FU);
        extra = 2U;
    }
    else if ((p[0] & 0xF8U) == 0xF0U)
    {
        cp = (uint32_t)(p[0] & 0x07U);
        extra = 3U;
    }
    else
    {
        *advance = 1U;
        return 0xFFFFFFFFU;
    }

    for (i = 0U; i < extra; i++)
    {
        if ((p[1U + i] & 0xC0U) != 0x80U)
        {
            *advance = 1U;
            return 0xFFFFFFFFU;
        }
        cp = (cp << 6) | (uint32_t)(p[1U + i] & 0x3FU);
    }
    *advance = (uint8_t)(1U + extra);
    return cp;
}

void oled_draw_text(uint8_t x, uint8_t y, const char *text)
{
    const uint8_t *p = (const uint8_t *)text;
    uint16_t cursor_x = x;

    if (text == NULL) return;

    while (*p != 0U)
    {
        uint8_t advance = 1U;
        uint32_t cp = oled_utf8_decode(p, &advance);
        const uint16_t *rows;
        uint16_t width;

        if (cp < 0x80U)
        {
            rows = oled_font_ascii((uint8_t)cp);
            width = OLED_FONT_ASCII_WIDTH;
        }
        else
        {
            rows = oled_font_cjk(cp);
            width = OLED_FONT_CJK_WIDTH;
        }

        if (rows != NULL)
        {
            if ((uint16_t)(cursor_x + width) > OLED_WIDTH) break; /* 超出右边界停止本行 */
            oled_draw_glyph(cursor_x, y, rows, (uint8_t)width);
            cursor_x = (uint16_t)(cursor_x + width);
        }
        p += advance;
    }
}

bool oled_send_page(uint8_t page)
{
    uint8_t cmds[3];

    if (page >= OLED_PAGE_COUNT) return false;

    cmds[0] = (uint8_t)(0xB0U + page); /* 页起始地址 0xB0..0xB7 */
    cmds[1] = 0x00U;                   /* 列低地址 0 */
    cmds[2] = 0x10U;                   /* 列高地址 0 */
    if (!oled_write(OLED_CTRL_CMD, cmds, (uint16_t)sizeof(cmds))) return false;
    return oled_write(OLED_CTRL_DATA, s_oled_buf[page], OLED_WIDTH);
}
