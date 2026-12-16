#ifndef KEY_H
#define KEY_H

/**
  * @file    key.h
  * @brief   五向按键（PE2 上 / PE3 下 / PE4 左 / PE5 右，上拉输入，按下为低；中键未接）
  * @author  sdadz-luo
  */

#include <stdbool.h>

typedef enum
{
    KEY_ID_UP = 0,
    KEY_ID_DOWN,
    KEY_ID_LEFT,
    KEY_ID_RIGHT,
    KEY_ID_COUNT
} KeyId;

/* 初始化按键状态（GPIO 上拉已由 CubeMX 配置） */
void key_init(void);

/* 周期扫描与消抖，更新按键状态与按下沿事件 */
void key_scan(void);

/* 指定键当前是否稳定按下 */
bool key_is_down(KeyId id);

/* 取指定键的按下沿事件（每次按下只返回一次 true，读取后清除） */
bool key_take_press(KeyId id);

#endif /* KEY_H */
