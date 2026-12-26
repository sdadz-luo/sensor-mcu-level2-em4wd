#ifndef TOF_HOLD_H
#define TOF_HOLD_H

/**
  * @file    tof_hold.h
  * @brief   定距跟随（ToF 位置环演示）：距离误差经位置式 PID（pid.c）计算车体速度目标（m/s）
  *          参数取自 g_app_params 的 hold_* 字段
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 位置环初始化/复位：按 g_app_params.hold_* 载入位置式 PID 参数并清状态；
   在 app_init 与每次进入定距跟随前调用（须在 TIM6 开始调用 tof_hold_update 前完成） */
void tof_hold_init(void);

/* 位置环单拍计算（位置式 PID）：valid=false、死区内或限幅<=0 输出 0 并复位 PID 状态；
   距离大于目标（目标更远）输出正速度前进，距离小于目标输出负速度后退；
   speed_mps 为编码器实测车体平均速度（m/s），作为误差变化率输入阻尼项且不使输出反向；
   输出限幅 ±g_app_params.hold_max_speed_mps；由 TIM6 10 ms 拍调用（纯计算，无阻塞） */
float tof_hold_update(bool valid, int16_t distance_mm, float speed_mps);

#endif /* TOF_HOLD_H */
