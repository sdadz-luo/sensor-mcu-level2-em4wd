#ifndef OLED_FONT_H
#define OLED_FONT_H

/**
  * @file    oled_font.h
  * @brief   OLED 点阵字库接口：ASCII 7x12 + 37 个汉字 12x12（点阵数据 oled_font.c）
  * @author  sdadz-luo
  */

#include <stdint.h>
#include <stddef.h>

#define OLED_FONT_ASCII_WIDTH  7U   /* ASCII 字符宽度（像素，含 1 列间距） */
#define OLED_FONT_CJK_WIDTH    12U  /* 汉字宽度（像素） */
#define OLED_FONT_HEIGHT       12U  /* 字高（像素，两种字库相同） */

#define OLED_FONT_ASCII_FIRST  0x20U /* 首个可显示 ASCII 字符（空格） */
#define OLED_FONT_ASCII_LAST   0x7EU /* 末个可显示 ASCII 字符（'~'） */
#define OLED_FONT_ASCII_COUNT  (OLED_FONT_ASCII_LAST - OLED_FONT_ASCII_FIRST + 1U)

#define OLED_FONT_CJK_COUNT    37U

/* 汉字字模表项：码点 + HEIGHT 行位图（每行 1 个 uint16_t，bit (WIDTH-1-x) 为第 x 列） */
typedef struct
{
    uint32_t codepoint;
    uint16_t rows[OLED_FONT_HEIGHT];
} OledFontCjk;

/* 取 ASCII 字模（返回 OLED_FONT_HEIGHT 行位图）；字符越界返回 NULL */
const uint16_t *oled_font_ascii(uint8_t ch);

/* 取汉字字模（返回 OLED_FONT_HEIGHT 行位图）；未收录返回 NULL */
const uint16_t *oled_font_cjk(uint32_t codepoint);

#endif /* OLED_FONT_H */
