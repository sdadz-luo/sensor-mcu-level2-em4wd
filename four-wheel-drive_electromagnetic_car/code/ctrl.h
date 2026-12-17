#ifndef CTRL_H
#define CTRL_H

/**
  * @file    ctrl.h
  * @brief   控制层：四轮速度增量式 PID 环（5 ms）与双PD 转向环（10 ms，差速分配 + 赛道元素状态机）
  * @author  sdadz-luo
  */

typedef enum
{
    TRACK_STRAIGHT = 0, /* 直道 */
    TRACK_SHARP_TURN,   /* 直角弯 */
    TRACK_ROUNDABOUT,   /* 圆环 */
    TRACK_SLOPE         /* 坡道 */
} TrackElement;

/* 初始化速度环与转向环 PID、目标值及赛道元素状态机 */
void ctrl_init(void);

/* 设置左右两侧目标线速度（m/s）：同侧两轮同速；
   哪两路电机对应实际左侧由装车标定确定 */
void ctrl_speed_set_target(float left_mps, float right_mps);

/* 5 ms 控制周期调用（TIM6 每拍）：读编码器速度、四轮速度增量式 PID、写电机占空比 */
void ctrl_speed_update(void);

/* 10 ms 控制周期调用（TIM6 每 2 拍）：读电磁横偏与 IMU 陀螺角速度
   （安装轴与正负方向装车标定），双PD 解算差速并更新左右目标速度 */
void ctrl_steer_update(void);

/* 当前识别到的赛道元素 */
TrackElement ctrl_steer_get_element(void);

#endif /* CTRL_H */
