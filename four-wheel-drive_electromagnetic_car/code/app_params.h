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
    float speed_kp;         /* 速度环 PI */
    float speed_ki;
    float steer_kp;         /* 方向环 PD */
    float steer_kd;
} AppParams;

extern AppParams g_app_params;

/* 恢复默认参数（实现阶段按方案填写数值） */
void app_params_init(void);

#endif /* APP_PARAMS_H */
