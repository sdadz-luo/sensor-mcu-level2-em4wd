/**
  * @file    tof_hold.c
  * @brief   定距跟随（ToF 位置环演示）位置环计算：距离误差 → 车体速度目标（m/s）
  * @author  sdadz-luo
  */

#include "headline.h"

float tof_hold_update(bool valid, int16_t distance_mm, float speed_mps)
{
    float target_mm;
    float dead_mm;
    float kp;
    float kd;
    float limit_mps;
    float err_mm;
    float err_eff_mm;
    float out_mps;

    if (!valid) return 0.0f;

    target_mm = g_app_params.hold_target_mm;
    dead_mm = g_app_params.hold_dead_mm;
    kp = g_app_params.hold_kp;
    kd = g_app_params.hold_kd;
    limit_mps = g_app_params.hold_max_speed_mps;
    if (dead_mm < 0.0f) dead_mm = 0.0f;
    if (limit_mps < 0.0f) limit_mps = 0.0f;

    /* 死区内保持不动；死区外减去死区宽度，使输出在死区边界连续起步 */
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
        return 0.0f;
    }

    out_mps = (kp * (err_eff_mm / 1000.0f)) - (kd * speed_mps);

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
