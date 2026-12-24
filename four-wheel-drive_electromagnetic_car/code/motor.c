/**
  * @file    motor.c
  * @brief   TB6612 四路电机驱动：TIM1 PWM（PE9/PE11/PE13/PE14，16 kHz）+
  *          方向 GPIO（PD3–PD10）+ STBY（PD11）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 方向脚 IN1/IN2：FL PD3/PD4、FR PD5/PD6、BL PD7/PD8、BR PD9/PD10；
   STBY 两片 TB6612 并联在 PD11 */
#define MOTOR_DIR_PINS ((uint16_t)(GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | \
                                   GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10))
#define MOTOR_STBY_PIN GPIO_PIN_11

/* TIM1 四路通道，下标顺序与 MotorId 一致（FL/FR/BL/BR = CH1–CH4） */
static const uint32_t s_motor_channel[MOTOR_COUNT] = {
    TIM_CHANNEL_1, TIM_CHANNEL_2, TIM_CHANNEL_3, TIM_CHANNEL_4};

/* 方向脚 IN1 引脚号，下标顺序与 MotorId 一致（FL/FR/BL/BR） */
static const uint16_t s_motor_in1_pin[MOTOR_COUNT] = {
    GPIO_PIN_3, GPIO_PIN_5, GPIO_PIN_7, GPIO_PIN_9};
/* 方向脚 IN2 引脚号，下标顺序与 MotorId 一致（FL/FR/BL/BR） */
static const uint16_t s_motor_in2_pin[MOTOR_COUNT] = {
    GPIO_PIN_4, GPIO_PIN_6, GPIO_PIN_8, GPIO_PIN_10};

/* 装车方向标定表（下标同 MotorId）：+1 为 pwm>0 对应车轮前进，-1 翻转驱动方向；
   电机线接反或安装方向与规定前进方向相反时，手动改对应项为 -1 */
static const int8_t s_motor_dir[MOTOR_COUNT] = {1, 1, 1, 1};

void motor_init(void)
{
    uint8_t i;

    /* 方向脚低、STBY 拉高；启动前打开 CCR 预装载（H7 HAL 的 TIM_OC_InitTypeDef
       没有该字段、CubeMX 无选项）；CCR 初值由 CubeMX 配置为 0 */
    HAL_GPIO_WritePin(GPIOD, MOTOR_DIR_PINS, GPIO_PIN_RESET);
    __HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_1);
    __HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_2);
    __HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_3);
    __HAL_TIM_ENABLE_OCxPRELOAD(&htim1, TIM_CHANNEL_4);
    HAL_GPIO_WritePin(GPIOD, MOTOR_STBY_PIN, GPIO_PIN_SET);

    for (i = 0U; i < MOTOR_COUNT; i++)
    {
        (void)HAL_TIM_PWM_Start(&htim1, s_motor_channel[i]);
    }
}

void motor_set_pwm(MotorId id, int32_t pwm)
{
    uint32_t compare;

    /* 先按驱动方向表翻转，再限幅到 ±MOTOR_PWM_MAX（±12750 = 85% 占空比） */
    pwm *= (int32_t)s_motor_dir[id];
    if (pwm > (int32_t)MOTOR_PWM_MAX) pwm = (int32_t)MOTOR_PWM_MAX;
    else if (pwm < -(int32_t)MOTOR_PWM_MAX) pwm = -(int32_t)MOTOR_PWM_MAX;

    if (pwm >= 0)
    {
        compare = (uint32_t)pwm;
        /* 正值 = 正转：IN1 高、IN2 低 */
        HAL_GPIO_WritePin(GPIOD, s_motor_in1_pin[id], GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOD, s_motor_in2_pin[id], GPIO_PIN_RESET);
    }
    else
    {
        compare = (uint32_t)(-pwm);
        /* 负值 = 反转：IN1 低、IN2 高 */
        HAL_GPIO_WritePin(GPIOD, s_motor_in1_pin[id], GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOD, s_motor_in2_pin[id], GPIO_PIN_SET);
    }

    switch (id)
    {
        case MOTOR_FL: __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, compare); break;
        case MOTOR_FR: __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_2, compare); break;
        case MOTOR_BL: __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, compare); break;
        case MOTOR_BR: __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_4, compare); break;
        default: break; /* 枚举哨兵 MOTOR_COUNT，调用方只传有效通道 */
    }
}

void motor_stop_all(void)
{
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 0U);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_2, 0U);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_3, 0U);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_4, 0U);
    HAL_GPIO_WritePin(GPIOD, MOTOR_DIR_PINS, GPIO_PIN_RESET);
}
