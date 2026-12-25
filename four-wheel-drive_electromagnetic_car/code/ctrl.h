#ifndef CTRL_H
#define CTRL_H

/**
  * @file    ctrl.h
  * @brief   控制层：四轮增量式速度 PID（5 ms）+ 双PD 转向（10 ms）+ 元素状态机与保护
  *          速度统一为真实速度 m/s（float，内部不舍入）；参数取自 g_app_params
  *          （默认值定义在 app_params.c 的 APP_DEFAULT_* 宏）
  * @author  sdadz-luo
  */

/* 赛道元素：直道 / 普通弯道 / 直角弯 / 圆环。
   圆环含入环确认与环内阶段（TRACK_SHARP_TURN 同时充当大偏差候选）；
   坡道识别与处理延后（当前不自动进入） */
typedef enum
{
    TRACK_STRAIGHT = 0,
    TRACK_CURVE,      /* 普通弯道（中等偏差，降速至 turn_speed_mps） */
    TRACK_SHARP_TURN, /* 直角弯（大偏差短时通过；持续够久/转角达标升格圆环） */
    TRACK_ROUNDABOUT  /* 圆环（入环确认与环内，累计转角接近一圈且误差回落出环） */
} TrackElement;

/* 诊断快照：控制中断写、主循环 ctrl_get_debug 临界区拷贝。
   目标/实测/差速单位均为真实速度 m/s（计算不舍入；
   测量侧速为同侧两轮平均） */
typedef struct
{
    float left_target_mps;   /* 左目标速度（m/s，基础速度叠加差速后） */
    float left_speed_mps;    /* 左实测速度（m/s，同侧两轮平均） */
    float right_target_mps;  /* 右目标速度（m/s，基础速度叠加差速后） */
    float right_speed_mps;   /* 右实测速度（m/s，同侧两轮平均） */
    float track_error;       /* 电磁横偏 err ∈ [-1,1]（采样无效时为 0） */
    float gyro_z_dps;        /* 陀螺 z 轴角速度 dps（IMU 异常时为 0） */
    float steer_output_mps;  /* 转向差速 Δv（m/s） */
    float track_element;     /* 当前赛道元素（TrackElement 枚举值） */
    float element_angle_deg; /* 元素段陀螺 z 轴累计转角（deg，仅大偏差/圆环状态累计） */
} CtrlDebug;

/* 初始化控制状态并按 g_app_params 当前值载入两环增益/限幅与基础目标；
   app_init 与每次菜单退出进入运行态前调用（清零 PID/起步/失效状态并吸收菜单新参数） */
void ctrl_init(void);

/* 5 ms 调用（仅运行态）：基础速度按起步/运行加速/减速三档物理加速度（m/s²）步进，
   叠加转向差速 Δv（m/s），四轮增量式 PID 以编码器真实速度（m/s）为反馈，
   输出直接作 PWM 比较值（±12750=85%） */
void ctrl_speed_update(void);

/* 10 ms 调用（仅循迹模式 APP_MODE_TRACK）：双PD 增益/限幅/死区由 ctrl_init() 从 g_app_params 载入；
   读电磁横偏与陀螺 z 轴，更新元素状态机（直道/普通弯道/直角弯/圆环；阈值/拍数/角度
   取自 g_app_params，默认值在 app_params.c、待实车标定），
   双PD 解算差速 Δv（m/s，不舍入）；电磁有效性=采样链路完整+幅值判据（em_track_is_valid），
   持续无效 g_app_params.em_invalid_stop_ticks 拍（默认 10 拍 = 100 ms）后降速至 0；
   IMU 异常按角速度 0 继续 */
void ctrl_steer_update(void);

/* 外部目标模式（遥控/定距跟随）：设置左右侧目标速度（m/s，内部硬限幅 ±1.80 m/s）。
   主循环调用，与 TIM6 中断共享，内部短临界区保护；转向环在外部目标模式下不运行 */
void ctrl_set_external_target(float left_mps, float right_mps);

/* 5 ms 调用（仅外部目标模式 APP_MODE_REMOTE / APP_MODE_HOLD）：左右侧目标按加速度
   斜坡步进后送入四轮增量式速度 PID（与循迹共用同一组 PID 与输出限幅） */
void ctrl_speed_update_external(void);

/* 拷贝诊断快照（内部短临界区，保证来自同一控制拍） */
void ctrl_get_debug(CtrlDebug *out);

#endif /* CTRL_H */
