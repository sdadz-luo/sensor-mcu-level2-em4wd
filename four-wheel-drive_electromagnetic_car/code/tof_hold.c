/**
  * @file    tof_hold.c
  * @brief   定距跟随（ToF 位置环演示）：距离误差经位置式 PID 输出车体速度目标（m/s）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 位置环 PID 实例：TIM6 10 ms 中断上下文调用，参数在进入定距跟随时由 tof_hold_init() 载入 */
static pid_pos_t s_hold_pid;

void tof_hold_init(void)
{
    float out_limit_mps = g_app_params.hold_max_speed_mps;

    if (out_limit_mps < 0.0f) out_limit_mps = 0.0f;

    /* 位置环只用比例 + 测量值微分（编码器速度阻尼，避免对 ToF 距离差分）；
       ki/kd/i_limit/dead 置 0；限幅 <= 0 时外层直接输出 0，PID 不启用限幅 */
    pid_pos_init(&s_hold_pid,
                 g_app_params.hold_kp, 0.0f, 0.0f, g_app_params.hold_kd,
                 0.0f, out_limit_mps, 0.0f);
}

float tof_hold_update(bool valid, int16_t distance_mm, float speed_mps)
{
    float target_mm;
    float dead_mm;
    float limit_mps;
    float err_mm;
    float err_eff_mm;
    float out_mps;

    if (!valid)
    {
        pid_pos_reset(&s_hold_pid);
        return 0.0f;
    }

    target_mm = g_app_params.hold_target_mm;
    dead_mm = g_app_params.hold_dead_mm;
    limit_mps = g_app_params.hold_max_speed_mps;
    if (dead_mm < 0.0f) dead_mm = 0.0f;
    if (limit_mps < 0.0f) limit_mps = 0.0f;

    /* 死区内输出 0 并清 PID 状态；死区外减去死区宽度，使输出在死区边界连续起步 */
    err_mm = (float)distance_mm - target_mm;
    if (err_mm > dead_mm)
    {
        err_eff_mm = err_mm - dead_mm;
    }
    else if (err_mm < -dead_mm)
    {
        err_eff_mm = err_mm + dead_mm;
    }
    else
    {
        pid_pos_reset(&s_hold_pid);
        return 0.0f;
    }

    if (limit_mps <= 0.0f)
    {
        pid_pos_reset(&s_hold_pid);
        return 0.0f;
    }

    /* 误差单位 m（正 = 目标更远需前进）；d_measure 为误差变化率估计：
       目标静止时距离误差导数 ≈ -车体速度（前进使距离误差减小） */
    out_mps = pid_pos_calc(&s_hold_pid, err_eff_mm / 1000.0f, -speed_mps);

    /* 阻尼只减弱本方向输出，不让车因减速项反向运动 */
    if (err_eff_mm > 0.0f)
    {
        if (out_mps < 0.0f) out_mps = 0.0f;
    }
    else
    {
        if (out_mps > 0.0f) out_mps = 0.0f;
    }

    if (out_mps > limit_mps) out_mps = limit_mps;
    if (out_mps < -limit_mps) out_mps = -limit_mps;
    return out_mps;
}
