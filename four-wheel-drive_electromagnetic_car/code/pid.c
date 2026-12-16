/**
  * @file    pid.c
  * @brief   位置式 PID 控制器（框架占位）
  * @author  sdadz-luo
  */

#include "headline.h"

void pid_init(Pid *p, float kp, float ki, float kd, float out_min, float out_max)
{
    (void)p;
    (void)kp;
    (void)ki;
    (void)kd;
    (void)out_min;
    (void)out_max;
}

void pid_reset(Pid *p)
{
    (void)p;
}

float pid_update(Pid *p, float setpoint, float measure, float dt)
{
    (void)p;
    (void)setpoint;
    (void)measure;
    (void)dt;
    return 0.0f;
}
