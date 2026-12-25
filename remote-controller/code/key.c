/**
  * @file    key.c
  * @brief   遥控器 12 键扫描：原始电平读取、两拍消抖、按下边沿锁存
  * @author  sdadz-luo
  */

#include "headline.h"

typedef struct
{
    GPIO_TypeDef *port; /* GPIO 端口基址 */
    uint16_t pin;       /* 引脚掩码（GPIO_PIN_x） */
} key_pin_t;

/* 索引 0..11 = K1..K12（原理图网络名；按键另一端接 GND，低电平有效） */
static const key_pin_t s_key_pins[KEY_COUNT] = {
    {GPIOA, GPIO_PIN_6},  /* K1 */
    {GPIOA, GPIO_PIN_7},  /* K2 */
    {GPIOB, GPIO_PIN_0},  /* K3 */
    {GPIOB, GPIO_PIN_1},  /* K4 */
    {GPIOB, GPIO_PIN_2},  /* K5 */
    {GPIOB, GPIO_PIN_10}, /* K6 */
    {GPIOA, GPIO_PIN_11}, /* K7 */
    {GPIOA, GPIO_PIN_12}, /* K8 */
    {GPIOB, GPIO_PIN_5},  /* K9 */
    {GPIOB, GPIO_PIN_6},  /* K10 */
    {GPIOA, GPIO_PIN_4},  /* K11 左摇杆按下 */
    {GPIOA, GPIO_PIN_5}   /* K12 右摇杆按下 */
};

static uint16_t s_raw_last; /* 上次扫描的原始按下位图 */
static uint16_t s_stable;   /* 消抖后的稳定按下位图 */
static uint16_t s_pressed;  /* 新按下边沿锁存 */

/* 读 12 键原始按下位图：引脚低电平（GPIO_PIN_RESET）为按下 */
static uint16_t key_read_raw(void)
{
    uint16_t bitmap = 0U;
    uint8_t i;

    for (i = 0U; i < KEY_COUNT; i++)
    {
        if (HAL_GPIO_ReadPin(s_key_pins[i].port, s_key_pins[i].pin) == GPIO_PIN_RESET)
        {
            bitmap |= (uint16_t)(1U << i);
        }
    }
    return bitmap;
}

void key_init(void)
{
    s_raw_last = 0U;
    s_stable = 0U;
    s_pressed = 0U;
}

void key_poll(void)
{
    uint16_t raw = key_read_raw();

    /* 相邻两拍原始值一致才更新稳定状态（10 ms 扫描 → 20 ms 消抖） */
    if (raw == s_raw_last)
    {
        s_pressed |= (uint16_t)(raw & (uint16_t)(~s_stable));
        s_stable = raw;
    }
    s_raw_last = raw;
}

uint16_t key_take_pressed(void)
{
    uint16_t pressed = s_pressed;

    s_pressed = 0U;
    return pressed;
}
