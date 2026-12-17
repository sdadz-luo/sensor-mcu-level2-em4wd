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

/* 诊断快照：供 VOFA 波形与后续屏幕仪表盘读取（控制中断更新、主循环拷贝）；
   左右为控制逻辑侧，通道↔车轮物理位置映射由装车标定确定。
   字段顺序即 VOFA 通道 0–7 顺序 */
typedef struct
{
    float left_target_mps;  /* 左目标线速度 m/s */
    float left_speed_mps;   /* 左实际线速度 m/s（同侧两轮平均） */
    float right_target_mps; /* 右目标线速度 m/s */
    float right_speed_mps;  /* 右实际线速度 m/s（同侧两轮平均） */
    float track_error;      /* 电磁横偏 err ∈ [-1, 1] */
    float gyro_z_dps;       /* 陀螺 z 轴角速度 dps（安装轴与符号装车标定） */
    float steer_output_mps; /* 转向环差速输出 m/s */
    float track_element;    /* 当前赛道元素（TrackElement 枚举值转 float） */
} CtrlDebug;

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

/* 请求停车（主循环调用，如串口 stop 命令）：置位锁存，TIM6 后续控制拍输出
   PWM 0 并跳过控制；锁存保持到 ctrl_release_stop() 被本地按键/屏幕调用 */
void ctrl_request_stop(void);

/* 解除停车锁存（仅本地按键/屏幕菜单调用，串口命令不调用） */
void ctrl_release_stop(void);

/* 拷贝诊断快照（主循环调用；内部短临界区保证 8 个 float 来自同一控制拍） */
void ctrl_get_debug(CtrlDebug *out);

#endif /* CTRL_H */
