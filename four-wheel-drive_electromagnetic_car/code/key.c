/**
  * @file    key.c
  * @brief   按键扫描状态机（移植自知识库 模块/按键扫描.md，GPIO 移植层见 key.h）
  * @author  sdadz-luo
  */

#include "headline.h"

/* ============================================================
 *  移植层——本模块唯一依赖具体 GPIO 库的地方（适配 STM32 HAL）
 *  按键：PE2 上 / PE3 下 / PE4 左 / PE5 右，上拉输入，低电平有效
 * ============================================================ */
typedef struct
{
    GPIO_TypeDef *port; /* GPIO 端口基址 */
    uint16_t pin;       /* 引脚掩码（GPIO_PIN_x） */
} key_pin_t;

#define KEY_PIN_0  {GPIOE, GPIO_PIN_2}  /* key[0] 上 */
#define KEY_PIN_1  {GPIOE, GPIO_PIN_3}  /* key[1] 下 */
#define KEY_PIN_2  {GPIOE, GPIO_PIN_4}  /* key[2] 左 */
#define KEY_PIN_3  {GPIOE, GPIO_PIN_5}  /* key[3] 右 */

/* 返回引脚电平：0=按下，1=松开（上拉输入，低电平有效） */
static inline bool key_gpio_read(key_pin_t pin)
{
    return (bool)HAL_GPIO_ReadPin(pin.port, pin.pin);
}

/* 读引脚适配宏：换平台时只需替换 key_pin_t / KEY_GPIO_READ 即可移植状态机 */
#define KEY_GPIO_READ(p) key_gpio_read(p)

/* 引脚映射表（索引与 key[] 对应：0 上、1 下、2 左、3 右；
   上拉输入由 CubeMX MX_GPIO_Init 配置） */
static const key_pin_t key_pins[KEY_COUNT] = {
    KEY_PIN_0, KEY_PIN_1, KEY_PIN_2, KEY_PIN_3
};

/* 按键状态与事件表（全局可见，供参数菜单读取按键状态；运行期不使用按键） */
struct keys key[KEY_COUNT] = {0};

/* 上次原始电平（初值 1=松开，上电首拍不会把未采样态当作按下）：两拍消抖用 */
static uint8_t s_raw_last[KEY_COUNT] = {1U, 1U, 1U, 1U};

/* 计时阈值换算为扫描周期数 */
#define LONG_PRESS_CYCLES    ((uint16_t)(KEY_LONG_PRESS_MS / KEY_SCAN_PERIOD_MS))
#define DOUBLE_WINDOW_CYCLES ((uint16_t)(KEY_DOUBLE_WINDOW_MS / KEY_SCAN_PERIOD_MS))

void key_read(void)
{
    /* 读取所有按键电平：相邻两拍原始电平一致才更新稳定电平（10 ms 扫描 → 20 ms 消抖） */
    for (uint32_t i = 0U; i < KEY_COUNT; i++)
    {
        uint8_t raw = 0U;

        if (KEY_GPIO_READ(key_pins[i]))
        {
            raw = 1U;
        }
        if (raw == s_raw_last[i])
        {
            key[i].key_sta = (raw != 0U);
        }
        s_raw_last[i] = raw;
    }

    /* 逐键状态机处理 */
    for (uint32_t i = 0U; i < KEY_COUNT; i++)
    {
        switch (key[i].state)
        {
        case KEY_STATE_IDLE:
            if (key[i].key_sta == 0)
            {
                /* 检测到按下：作为第一击，进入计时 */
                key[i].state          = KEY_STATE_PRESSED;
                key[i].time           = 0U;
                key[i].long_triggered = false;
                key[i].double_pending = false;
            }
            break;

        case KEY_STATE_PRESSED:
            key[i].time++;
            /* 长按检测（只触发一次） */
            if (!key[i].long_triggered && key[i].time >= LONG_PRESS_CYCLES)
            {
                key[i].long_flag      = true;
                key[i].long_triggered = true;
            }
            /* 检测到松开 */
            if (key[i].key_sta == 1)
            {
                if (key[i].long_triggered)
                {
                    /* 长按触发后松开：不产生单击/双击 */
                    key[i].state = KEY_STATE_IDLE;
                }
                else if (key[i].double_pending)
                {
                    /* 第二击的短按松开 → 双击 */
                    key[i].double_flag = true;
                    key[i].state       = KEY_STATE_IDLE;
                }
                else
                {
                    /* 第一击的短按松开 → 开双击窗口，等第二击或超时 */
                    key[i].double_time = DOUBLE_WINDOW_CYCLES;
                    key[i].state       = KEY_STATE_WAIT_DOUBLE;
                }
            }
            break;

        case KEY_STATE_WAIT_DOUBLE:
            if (key[i].key_sta == 0)
            {
                /* 窗口内再次按下 → 记为第二击，长按检测照常生效 */
                key[i].state          = KEY_STATE_PRESSED;
                key[i].time           = 0U;
                key[i].long_triggered = false;
                key[i].double_pending = true;
            }
            else if (key[i].double_time > 0U)
            {
                key[i].double_time--;
                if (key[i].double_time == 0U)
                {
                    /* 窗口内没有第二击 → 确认单击 */
                    key[i].single_flag = true;
                    key[i].state       = KEY_STATE_IDLE;
                }
            }
            break;

        default:
            key[i].state = KEY_STATE_IDLE;
            break;
        }
    }
}
