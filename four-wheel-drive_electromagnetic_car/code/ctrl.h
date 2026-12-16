#ifndef CTRL_H
#define CTRL_H

/**
  * @file    ctrl.h
  * @brief   控制层：四轮速度 PI 环（1 kHz）与方向环（200 Hz，差速分配 + 赛道元素状态机）
  * @author  sdadz-luo
  */

typedef enum
{
    TRACK_STRAIGHT = 0,
    TRACK_SHARP_TURN,
    TRACK_ROUNDABOUT,
    TRACK_SLOPE
} TrackElement;

/* 初始化速度环与方向环 PID、目标值及赛道元素状态机 */
void ctrl_init(void);

/* 设置目标线速度（m/s）：左侧（FL/BL）、右侧（FR/BR） */
void ctrl_speed_set_target(float left_mps, float right_mps);

/* 1 kHz 控制周期调用：读编码器速度、四轮速度 PI、写电机占空比 */
void ctrl_speed_update(void);

/* 200 Hz 控制周期调用：读电磁横偏解算差速，更新左右目标速度 */
void ctrl_steer_update(void);

/* 当前识别到的赛道元素 */
TrackElement ctrl_steer_get_element(void);

#endif /* CTRL_H */
