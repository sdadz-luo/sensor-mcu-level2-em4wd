#ifndef PID_H
#define PID_H

/**
  * @file    pid.h
  * @brief   位置式 PID：积分限幅与输出限幅，供速度环（1 kHz）与方向环（200 Hz）共用
  * @author  sdadz-luo
  */

typedef struct
{
    float kp;
    float ki;
    float kd;
    float integ;      /* 积分项累计值 */
    float prev_error; /* 上次误差，微分用 */
    float out_min;
    float out_max;
} Pid;

/* 初始化系数与输出限幅（积分限幅取输出限幅） */
void pid_init(Pid *p, float kp, float ki, float kd, float out_min, float out_max);

/* 清积分与上次误差（模式切换时调用） */
void pid_reset(Pid *p);

/* 计算一拍输出（dt 单位 s，由调用方保证定周期） */
float pid_update(Pid *p, float setpoint, float measure, float dt);

#endif /* PID_H */
