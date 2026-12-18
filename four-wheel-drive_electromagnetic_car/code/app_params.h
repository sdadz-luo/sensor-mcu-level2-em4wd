#ifndef APP_PARAMS_H
#define APP_PARAMS_H

/**
  * @file    app_params.h
  * @brief   参数表：速度、增益与阈值集中管理（调试时可在线修改）
  * @author  sdadz-luo
  */

#include <stdbool.h>

typedef struct
{
    float cruise_speed_mps; /* 直道巡航速度 m/s（进入速度环前换算为 5 ms 原始计数） */
    float turn_speed_mps;   /* 弯道/直角弯速度 m/s */

    /* 速度环：增量式 PID，5 ms（200 Hz）周期整定；增益按每次调用计；
       PID 误差用编码器 5 ms 原始计数增量（目标 m/s 已按 CTRL_COUNTS_PER_MPS 换算），
       输出直接为 PWM 比较值（CCR 计数，±12750 = 85% 占空比）；
       输出限幅同时起抗积分饱和作用，无独立积分限幅；速度环参数不进 Flash */
    float speed_kp;         /* 比例增益 */
    float speed_ki;         /* 积分增益 */
    float speed_kd;         /* 微分增益 */
    float speed_out_limit;  /* 输出限幅：PWM 比较值（±12750 = 85% 占空比，对称） */
    float speed_dead;       /* 误差死区：|err| ≤ dead（计数/5 ms）时保持上次输出，≤ 0 表示不启用 */

    /* 转向环：双PD，10 ms（100 Hz）周期整定；增益按每次调用计。
       kp/kp2/kd 作用在归一化横偏 err ∈ [-1, 1] 上，
       kd2 作用在陀螺仪角速度上，量纲不同分开整定。
       装车标定后再定符号并整定增益：电机/编码器通道↔车轮位置及正方向、
       线圈通道↔物理位置及极性、IMU 安装轴与角速度符号均由装车后标定确定，
       代码不预设各模块的物理位置与朝向；其中 kp/kp2/kd/kd2 可保存到 Flash */
    float steer_kp;         /* 线性比例 */
    float steer_kp2;        /* 非线性比例：e*|e| */
    float steer_kd;         /* 误差微分 */
    float steer_kd2;        /* 测量值微分：陀螺仪角速度（安装轴装车标定） */
    float steer_err_limit;  /* 误差限幅，略大于横偏上限（≈1.0） */
    float steer_out_limit;  /* 输出限幅：差速 Δv（m/s，对称） */
    float steer_dead;       /* 死区：|err| ≤ dead 时只保留 kd2 阻尼项 */
} AppParams;

/* 全局参数表实例：app_params_init 填充后供菜单编辑与控制环读取 */
extern AppParams g_app_params;

/* 初始化：先填默认参数，再从内部 Flash 日志加载已保存的
   两个速度 + steer_kp/kp2/kd/kd2（速度环参数、转向限幅/死区不保存） */
void app_params_init(void);

/* 恢复全部参数为默认值（仅 RAM，不写 Flash） */
void app_params_restore_defaults(void);

/* 把 cruise/turn 速度与 steer_kp/kp2/kd/kd2 追加保存到内部 Flash 日志
   （每槽 32 B，共 512 槽；不擦除固件），成功返回 true，日志满或写失败返回 false */
bool app_params_save(void);

#endif /* APP_PARAMS_H */
