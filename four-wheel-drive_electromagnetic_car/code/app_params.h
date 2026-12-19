#ifndef APP_PARAMS_H
#define APP_PARAMS_H

/**
  * @file    app_params.h
  * @brief   全局参数表（单一事实源）：速度、增益与限幅
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
    /* 速度统一为整数脉冲/5 ms（5 ms 编码器计数增量；1 脉冲≈0.03424 m/s，1 m/s≈29.21 脉冲）。
       两速度可存 Flash、菜单以 1 脉冲步长调节并显示对应 m/s */
    uint16_t cruise_speed_pulse; /* 直道巡航速度（整数脉冲/5 ms） */
    uint16_t turn_speed_pulse;   /* 弯道/直角弯速度（整数脉冲/5 ms） */

    /* 速度环：增量式 PID，5 ms 周期、按每次调用整定；误差/输出同脉冲域，
       输出限幅直接为 PWM 比较值 ±12750（85%），无独立积分限幅；不存 Flash */
    float speed_kp;
    float speed_ki;
    float speed_kd;
    float speed_out_limit; /* ±12750 对称限幅 */
    float speed_dead;      /* 误差死区（脉冲/5 ms），≤0 不启用 */

    /* 转向环：双PD，10 ms 周期；kp/kp2/kd 作用在 err∈[-1,1]，kd2 作用在陀螺 dps；
       输出为左右差速 Δv（整数脉冲/5 ms）；kp/kp2/kd/kd2 可存 Flash */
    float steer_kp;
    float steer_kp2;
    float steer_kd;
    float steer_kd2;
    float steer_err_limit; /* 比例项误差限幅（横偏上限 1.0） */
    float steer_out_limit; /* 差速限幅（脉冲/5 ms，≤0 不限） */
    float steer_dead;      /* 死区内仅保留 kd2 阻尼 */
} AppParams;

extern AppParams g_app_params;

/* 填充默认值并加载 Flash 日志（仅 6 个持久化字段：两速度、转向 4 增益） */
void app_params_init(void);

/* 全部恢复默认值（仅 RAM） */
void app_params_restore_defaults(void);

/* 追加保存 6 个参数到内部 Flash 日志（32 B/槽×512 槽，不擦除）；满/失败返回 false */
bool app_params_save(void);

#endif /* APP_PARAMS_H */
