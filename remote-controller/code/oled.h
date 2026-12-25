#ifndef OLED_H
#define OLED_H

/**
  * @file    oled.h
  * @brief   SSD1306 128x64 OLED I2C 驱动（I2C1：PB8 SCL / PB9 SDA，400 kHz，地址 0x78）
  *          帧缓冲 1024 B（页格式）；按页发送便于主循环每 10 ms 分拍刷新（每页约 3 ms）
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

#define OLED_WIDTH       128U
#define OLED_HEIGHT      64U
#define OLED_PAGE_COUNT  (OLED_HEIGHT / 8U)

/* SSD1306 7 位地址 0x3C 左移 1 位（HAL 接口要求 8 位格式） */
#define OLED_ADDRESS     0x78U

/* 屏幕安装方向：正装为 0xA1/0xC8；屏幕倒置时改为 0xA0/0xC0 */
#define OLED_SEG_REMAP_CMD 0xA1U /* 段重映射：列 127→SEG0 */
#define OLED_COM_SCAN_CMD  0xC8U /* COM 反向扫描 */

/* 初始化：发初始化命令并清屏（向 8 页写 0）；失败返回 false，不阻塞启动 */
bool oled_init(void);

/* 清空帧缓冲（仅 RAM，不发送屏幕） */
void oled_clear(void);

/* 在帧缓冲画一行 UTF-8 文本（ASCII 7x12、收录汉字 12x12）；
   超出右边界停止，未收录字符跳过不占位 */
void oled_draw_text(uint8_t x, uint8_t y, const char *text);

/* 发送帧缓冲第 page 页（0..7，每页 8 行 × 128 列）到屏幕；失败返回 false */
bool oled_send_page(uint8_t page);

#endif /* OLED_H */
