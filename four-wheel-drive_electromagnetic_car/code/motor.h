#ifndef MOTOR_H
#define MOTOR_H

/**
  * @file    motor.h
  * @brief   TB6612 四路电机驱动：TIM1 PWM（PE9/PE11/PE13/PE14，16 kHz）+
  *          方向 GPIO（PD3–PD10）+ STBY（PD11）
  * @author  sdadz-luo
  */

#include <stdint.h>

/* 电机逻辑通道：FL=TIM1_CH1，FR=CH2，BL=CH3，BR=CH4（与编码器通道一一对应）；
   通道与车轮物理位置/左右归属装车后在上层标定，驱动方向在 motor.c 方向表标定 */
typedef enum
{
    MOTOR_FL = 0,
    MOTOR_FR,
    MOTOR_BL,
    MOTOR_BR,
    MOTOR_COUNT
} MotorId;

/* 初始化：方向脚低、STBY 拉高、启动四路 PWM（占空比 0） */
void motor_init(void);

/* TIM1 PWM 周期计数 ARR+1 = 15000（16 kHz）：占空比比例 × MOTOR_PWM_PERIOD 得 CCR 比较值 */
#define MOTOR_PWM_PERIOD 15000U
/* 驱动级硬限幅：85% 占空比上限 = 12750 计数（软件输出限幅改大时仍被此限幅截断） */
#define MOTOR_PWM_MAX 12750U

/* 设置 PWM 输出：id 须为有效 MotorId（FL/FR/BL/BR）；pwm 为带符号 CCR 比较值（int32_t，
   按 motor.c 方向表校正后：正值车轮前进、负值反转，|pwm| 直接作为比较值；
   0–MOTOR_PWM_PERIOD 对应 0–100% 占空比）；驱动内限幅到 ±MOTOR_PWM_MAX（85% 占空比） */
void motor_set_pwm(MotorId id, int32_t pwm);

/* 四路 PWM 清零停止 */
void motor_stop_all(void);

#endif /* MOTOR_H */
