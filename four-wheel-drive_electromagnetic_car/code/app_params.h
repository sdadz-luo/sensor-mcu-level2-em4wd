#ifndef APP_PARAMS_H
#define APP_PARAMS_H

/**
  * @file    app_params.h
  * @brief   参数表：速度、增益与阈值集中管理（调试时可在线修改）
  * @author  sdadz-luo
  */

typedef struct
{
    float cruise_speed_mps; /* 直道巡航速度 m/s */
    float turn_speed_mps;   /* 弯道/直角弯速度 m/s */

    /* 速度环：增量式 PID，5 ms（200 Hz）周期整定；增益按每次调用计；
       输出限幅同时起抗积分饱和作用，无独立积分限幅 */
    float speed_kp;         /* 比例增益 */
    float speed_ki;         /* 积分增益 */
    float speed_kd;         /* 微分增益 */
    float speed_out_limit;  /* 输出限幅：占空比（-1.0 ~ 1.0，对称） */
    float speed_dead;       /* 误差死区：|err| ≤ dead 时保持上次输出，≤ 0 表示不启用 */

    /* 转向环：双PD，10 ms（100 Hz）周期整定；增益按每次调用计。
       kp/kp2/kd 作用在归一化横偏 err ∈ [-1, 1] 上，
       kd2 作用在陀螺仪角速度上，量纲不同分开整定。
       装车标定后再定符号并整定增益：电机/编码器通道↔车轮位置及正方向、
       线圈通道↔物理位置及极性、IMU 安装轴与角速度符号均由装车后标定确定，
       代码不预设各模块的物理位置与朝向 */
    float steer_kp;         /* 线性比例 */
    float steer_kp2;        /* 非线性比例：e*|e| */
    float steer_kd;         /* 误差微分 */
    float steer_kd2;        /* 测量值微分：陀螺仪角速度（安装轴装车标定） */
    float steer_err_limit;  /* 误差限幅，略大于横偏上限（≈1.0） */
    float steer_out_limit;  /* 输出限幅：差速 Δv（m/s，对称） */
    float steer_dead;       /* 死区：|err| ≤ dead 时只保留 kd2 阻尼项 */
} AppParams;

extern AppParams g_app_params;

/* 恢复默认参数（实现阶段按方案填写数值） */
void app_params_init(void);

#endif /* APP_PARAMS_H */
