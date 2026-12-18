/**
  * @file    ctrl.c
  * @brief   控制层：四轮速度增量式 PID 环与双PD 转向环（框架占位）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 诊断快照：控制中断更新、主循环经 ctrl_get_debug 拷贝；
   当前控制环为框架占位，字段保持初值 0，随控制实现填充 */
static CtrlDebug s_ctrl_debug;

/* 停车锁存：主循环置位/清除，TIM6 控制中断只读；
   停车时仅停转向/速度 PID 与 PWM 输出，编码器与电磁采样不受影响 */
static volatile bool s_stop_latched;

void ctrl_init(void)
{
    s_stop_latched = false;
    memset(&s_ctrl_debug, 0, sizeof(s_ctrl_debug));
}

void ctrl_speed_set_target(float left_mps, float right_mps)
{
    (void)left_mps;
    (void)right_mps;
}

void ctrl_speed_update(void)
{
    if (s_stop_latched)
    {
        motor_stop_all();
        return;
    }
}

void ctrl_steer_update(void)
{
    if (s_stop_latched) return;
}

TrackElement ctrl_steer_get_element(void)
{
    return TRACK_STRAIGHT;
}

void ctrl_request_stop(void)
{
    s_stop_latched = true;
}

void ctrl_release_stop(void)
{
    s_stop_latched = false;
}

bool ctrl_is_stopped(void)
{
    return s_stop_latched;
}

void ctrl_get_debug(CtrlDebug *out)
{
    uint32_t primask;

    primask = __get_PRIMASK();
    __disable_irq();
    *out = s_ctrl_debug;
    __set_PRIMASK(primask);
}
