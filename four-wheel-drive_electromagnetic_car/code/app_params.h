#ifndef APP_PARAMS_H
#define APP_PARAMS_H

/**
  * @file    app_params.h
  * @brief   全局参数表（单一事实源）：速度、增益与限幅
  * @author  sdadz-luo
  */

#include <stdbool.h>

typedef struct
{
    /* 速度统一为真实速度 m/s（float，计算不舍入）；菜单以 0.01 m/s 步长调节、
       屏幕显示两位小数，两速度可存 Flash */
    float cruise_speed_mps; /* 直道巡航速度（m/s） */
    float turn_speed_mps;   /* 弯道/直角弯速度（m/s） */

    /* 速度环：增量式 PID，5 ms 周期、按每次调用整定；误差单位 m/s，
       输出限幅直接为 PWM 比较值 ±12750（85%），无独立积分限幅；
       全部速度环参数不进菜单/Flash，只改 app_params.c 默认值 */
    float speed_kp;
    float speed_ki;
    float speed_kd;
    float speed_out_limit; /* ±12750 对称限幅 */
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
} AppParams;

extern AppParams g_app_params;

/* 填充默认值并加载 Flash 日志（仅 6 个持久化字段：两速度、转向 4 增益） */
void app_params_init(void);

/* 全部恢复默认值（仅 RAM） */
void app_params_restore_defaults(void);

/* 追加保存 6 个参数到内部 Flash 日志（32 B/槽×512 槽，不擦除）；满/失败返回 false */
bool app_params_save(void);

#endif /* APP_PARAMS_H */
