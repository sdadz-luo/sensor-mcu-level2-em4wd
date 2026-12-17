/**
  * @file    ctrl.c
  * @brief   控制层：四轮速度增量式 PID 环与双PD 转向环（框架占位）
  * @author  sdadz-luo
  */

#include "headline.h"

void ctrl_init(void)
{
}

void ctrl_speed_set_target(float left_mps, float right_mps)
{
    (void)left_mps;
    (void)right_mps;
}

void ctrl_speed_update(void)
{
}

void ctrl_steer_update(void)
{
}

TrackElement ctrl_steer_get_element(void)
{
    return TRACK_STRAIGHT;
}
