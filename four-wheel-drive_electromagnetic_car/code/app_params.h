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
    float turn_speed_mps;   /* 弯道/直角弯/圆环速度（m/s） */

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
    float element_enter_ratio;       /* 元素对占比（前后向对幅值/总幅值）达到则进元素候选（直角弯/圆环） */
    float element_exit_ratio;        /* 元素对占比回落到此以下则元素候选结束（迟滞带） */
    uint16_t element_confirm_ticks;  /* 元素切换连续确认拍数（10 ms/拍） */
    uint16_t roundabout_enter_ticks; /* 元素候选持续拍数达到则升格圆环 */
    float roundabout_enter_deg;      /* 元素候选段累计转角达到则升格圆环（deg） */
    float roundabout_exit_deg;       /* 环内累计转角达到且误差回落则出环（deg） */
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
