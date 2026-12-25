#ifndef TOF_HOLD_H
#define TOF_HOLD_H

/**
  * @file    tof_hold.h
  * @brief   定距跟随（ToF 位置环演示）：按前方最近目标距离计算车体速度目标（m/s）
  *          纯计算函数，参数取自 g_app_params 的 hold_* 字段
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 位置环单拍计算：valid=false 或距离在死区内输出 0；
   距离大于目标（目标更远）输出正速度前进，距离小于目标输出负速度后退；
   speed_mps 为编码器实测车体平均速度（m/s），用于阻尼且不使输出反向；
   输出限幅 ±g_app_params.hold_max_speed_mps；由 TIM6 10 ms 拍调用（纯计算，无阻塞） */
float tof_hold_update(bool valid, int16_t distance_mm, float speed_mps);

#endif /* TOF_HOLD_H */
