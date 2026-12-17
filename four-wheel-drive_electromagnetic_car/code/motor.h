#ifndef MOTOR_H
#define MOTOR_H

/**
  * @file    motor.h
  * @brief   TB6612 四路电机驱动：TIM1 PWM（PE9/PE11/PE13/PE14，17 kHz）+
  *          方向 GPIO（PD3–PD10）+ STBY（PD11）
  * @author  sdadz-luo
  */

/* 电机逻辑通道：FL=TIM1_CH1，FR=CH2，BL=CH3，BR=CH4（与编码器通道一一对应）；
   通道与车轮物理位置的对应及正转方向符号装车后标定 */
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

/* 设置占空比：duty ∈ [-1.0, 1.0]，正值为正转；内部换算方向脚与 CCR */
void motor_set_duty(MotorId id, float duty);

/* 四路 PWM 清零停止 */
void motor_stop_all(void);

#endif /* MOTOR_H */
