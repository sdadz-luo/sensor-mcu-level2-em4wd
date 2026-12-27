#ifndef APP_PARAMS_H
#define APP_PARAMS_H

/**
  * @file    app_params.h
  * @brief   全局参数表（单一事实源）：速度、增益、限幅、定距跟随与元素/电磁判据；
  *          默认值在 app_params.c 的 APP_DEFAULT_* 宏
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 除菜单可调的两速度与转向 4 增益（可存 Flash）外，其余字段不进菜单/Flash，
   默认值由 app_params.c 的 APP_DEFAULT_* 宏经 app_params_restore_defaults() 载入 */
typedef struct
{
    /* 速度统一为真实速度 m/s（float，计算不舍入）；菜单以 0.01 m/s 步长调节、
       屏幕显示两位小数，两速度可存 Flash */
    float cruise_speed_mps; /* 直道巡航速度（m/s） */
    float turn_speed_mps;   /* 弯道/圆环速度（m/s） */

    /* 速度环：增量式 PID，5 ms 周期、按每次调用整定；误差单位 m/s，
       PID 输出为 PWM 占空比比例（0–1），输出限幅 ±0.85（85% 占空比），
       ctrl 乘 PWM 周期转 CCR 比较值；无独立积分限幅；
       全部速度环参数不进菜单/Flash，只改 app_params.c 默认值 */
    float speed_kp;
    float speed_ki;
    float speed_kd;
    float speed_out_limit; /* ±占空比对称限幅（0–1，0 不限） */
    float speed_dead;      /* 误差死区（m/s），≤0 不启用 */

    /* 转向环：双PD，10 ms 周期；kp/kp2/kd 作用在 err∈[-1,1]，kd2 作用在陀螺 dps；
       输出为左右差速 Δv（m/s）；kp/kp2/kd/kd2 可存 Flash；
       err_limit/out_limit/dead 不进菜单/Flash，只改 app_params.c 默认值 */
    float steer_kp;
    float steer_kp2;
    float steer_kd;
    float steer_kd2;
    float steer_err_limit; /* 比例项误差限幅（横偏上限 1.0） */
    float steer_out_limit; /* 差速限幅（m/s，≤0 不限） */
    float steer_dead;      /* 死区内仅保留 kd2 阻尼 */

    /* 定距跟随（ToF 位置环演示）：不持久化、不进菜单，只改 app_params.c 默认值 */
    float hold_target_mm;     /* 目标距离（mm） */
    float hold_dead_mm;       /* 距离死区（mm，± 死区内输出 0） */
    float hold_kp;            /* 位置环比例：输出速度 m/s ÷ 距离误差 m */
    float hold_kd;            /* 速度阻尼：输出速度 m/s ÷ 实测车体速度 m/s */
    float hold_max_speed_mps; /* 输出速度限幅（m/s，绝对值） */

    /* 电磁幅值有效性判据（em_track，10 ms 采样拍）：不持久化、不进菜单，
       只改 app_params.c 默认值；阈值待实车标定 */
    float em_sum_min;              /* 四通道总幅值下限（ADC 计数），低于视为丢线；循迹对幅值也低于此值时 err 置 0 */
    uint16_t em_adc_sat_threshold; /* 单通道饱和阈值（ADC 计数），达到视为削顶 */

    /* 赛道元素检测（ctrl，10 ms 控制拍，方案 C 线圈布局）：不持久化、不进菜单，
       只改 app_params.c 默认值；阈值/拍数/角度初值待实车标定 */
    float curve_err_enter;           /* |err| 达到则进普通弯道（err 为左右向对差和比） */
    float curve_err_exit;            /* |err| 低于则回直道（迟滞带） */
    float element_enter_ratio;       /* 单侧元素强信号门限：element_ratio 达到则视为一个“口/切点”信号 */
    float element_exit_ratio;        /* 强信号消失门限（迟滞带），低于此值后才能识别下一个口 */
    float element_imbalance_min;     /* 元素触发左右不平衡度下限 |CH0−CH3|/(CH0+CH3)：
                                        低于此值判双侧导线（十字，不触发），达到才作为单侧口信号 */
    float element_entry_weight;      /* 圆环入环阶段：转向侧 CH1/CH2 归一化电感值加权系数（1.0 不启用） */
    float element_ring_weight;       /* 圆环内阶段：转向侧 CH1/CH2 归一化电感值加权系数（1.0 不启用） */
    float element_exit_weight;       /* 圆环出环阶段：反侧 CH1/CH2 归一化电感值加权系数（1.0 不启用） */
    uint16_t element_confirm_ticks;  /* 元素信号/口连续确认拍数（10 ms/拍），用于口信号消抖与直弯切换 */
    float roundabout_entry_arm_dist_m;    /* 记录首口后至少行驶此距离，第二个单侧口信号才按入环处理 */
    float roundabout_entry_timeout_dist_m;/* 记录首口后超过此距离未出现第二个口，复位首口标记 */
    float roundabout_entry_angle_deg;     /* 入环阶段强加权持续的累计转角（达到后切换环内加权） */
    float roundabout_exit_arm_dist_m;     /* 入环后至少行驶此距离，才接受出环口信号或角度出环 */
    float roundabout_exit_deg;            /* 累计转角达到此值且误差回落时出环（无出环口信号时兜底） */
    float roundabout_exit_hold_dist_m;    /* 出环反向加权持续的行驶距离，结束后回直道 */
    float element_angle_limit_deg;   /* 元素段累计转角限幅（deg） */
    uint16_t em_invalid_stop_ticks;  /* 电磁连续无效拍数达到则基础目标降 0 */
} AppParams;

extern AppParams g_app_params;

/* 填充默认值并加载 Flash 日志（仅 6 个持久化字段：两速度、转向 4 增益） */
void app_params_init(void);

/* 全部恢复默认值（仅 RAM） */
void app_params_restore_defaults(void);

/* 追加保存 6 个参数到内部 Flash 日志（32 B/槽×512 槽，不擦除）；满/失败返回 false */
bool app_params_save(void);

#endif /* APP_PARAMS_H */
