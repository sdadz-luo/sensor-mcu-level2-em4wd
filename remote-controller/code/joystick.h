#ifndef JOYSTICK_H
#define JOYSTICK_H

/**
  * @file    joystick.h
  * @brief   双摇杆 ADC 采样与归一化（ADC1 四通道扫描 + DMA1_Channel1 循环，12 位）
  *          通道顺序 0=LH(PA0) 1=LV(PA1) 2=RH(PA2) 3=RV(PA3)；
  *          归一化按每轴实测端点 [RAW_MIN, RAW_MAX] 映射到 ±1（中心 2048）；
  *          死区仅作用在中心 ±0.05（死区内输出 0），最外围无死区
  * @author  sdadz-luo
  */

#include <stdbool.h>

#define JOYSTICK_AXIS_LH    0U /* 左摇杆 X（PA0/ADC1_IN0）：差速 */
#define JOYSTICK_AXIS_LV    1U /* 左摇杆 Y（PA1/ADC1_IN1）：油门（前进/后退） */
#define JOYSTICK_AXIS_RH    2U /* 右摇杆 X（PA2/ADC1_IN2）：原地自转 */
#define JOYSTICK_AXIS_RV    3U /* 右摇杆 Y（PA3/ADC1_IN3）：首版预留 */
#define JOYSTICK_AXIS_COUNT 4U

/* 轴符号（+1.0f / -1.0f）：前推/右推为正；装板后按实车方向改 */
#define JOYSTICK_SIGN_LH 1.0f
#define JOYSTICK_SIGN_LV 1.0f
#define JOYSTICK_SIGN_RH 1.0f
#define JOYSTICK_SIGN_RV 1.0f

/* 12 位 ADC：中位 2048；死区 ±0.05 归一化（中心约 ±102 LSB，仅中心有效） */
#define JOYSTICK_ADC_CENTER 2048.0f
#define JOYSTICK_DEADZONE   0.05f

/* 每轴 ADC 端点（12 位 raw）：推到底实测填入，使有效电气行程端点对应 ±1。
   默认 0/4095 为理论满量程；若摇杆推到底前 raw 已饱和（电位器电气行程小于机械行程），
   把饱和值填入后最外围不再“不动”。 */
#define JOYSTICK_LH_RAW_MIN 0U
#define JOYSTICK_LH_RAW_MAX 4095U
#define JOYSTICK_LV_RAW_MIN 0U
#define JOYSTICK_LV_RAW_MAX 4095U
#define JOYSTICK_RH_RAW_MIN 0U
#define JOYSTICK_RH_RAW_MAX 4095U
#define JOYSTICK_RV_RAW_MIN 0U
#define JOYSTICK_RV_RAW_MAX 4095U

typedef struct
{
    float lh;      /* 左 X：-1.0..+1.0（死区内为 0） */
    float lv;      /* 左 Y */
    float rh;      /* 右 X */
    float rv;      /* 右 Y（首版预留） */
    bool centered; /* 四轴全部在死区内（摇杆回中） */
} JoystickState;

/* 启动 ADC 校准与 DMA 连续采样（DMA 时钟由 MX_DMA_Init 在前开启） */
void joystick_init(void);

/* 10 ms 周期调用：从 DMA 缓冲换算四轴归一化值（死区抑制抖动，不额外滤波） */
void joystick_update(void);

/* 读取最近一次 joystick_update() 的结果 */
const JoystickState *joystick_get(void);

#endif /* JOYSTICK_H */
