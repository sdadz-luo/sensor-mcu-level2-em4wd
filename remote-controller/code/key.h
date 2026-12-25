#ifndef KEY_H
#define KEY_H

/**
  * @file    key.h
  * @brief   遥控器 12 键扫描（独立按键接地、低有效、MCU 内部上拉）
  *          10 ms 调用、连续两拍一致消抖；只输出“新按下”边沿，不做长按/双击
  * @author  sdadz-luo
  */

#include <stdint.h>

#define KEY_COUNT 12U

/* 按下位图：bit0..bit11 对应 K1..K12 */
#define KEY_BIT_K1  (1U << 0)  /* 预留 */
#define KEY_BIT_K2  (1U << 1)  /* 预留 */
#define KEY_BIT_K5  (1U << 4)  /* 速度上限 + */
#define KEY_BIT_K6  (1U << 5)  /* 速度上限 - */
#define KEY_BIT_K12 (1U << 11) /* 右摇杆按下：急停锁存/解除 */

/* 清零内部消抖状态（引脚方向与上拉由 MX_GPIO_Init 配置） */
void key_init(void);

/* 10 ms 周期调用：读取 12 键原始电平，连续两次扫描一致才更新稳定状态 */
void key_poll(void);

/* 取走自上次调用以来的“新按下”边沿位图（返回并清零锁存） */
uint16_t key_take_pressed(void);

#endif /* KEY_H */
