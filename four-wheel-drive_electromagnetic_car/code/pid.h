#ifndef PID_H
#define PID_H

/**
  * @file    pid.h
  * @brief   PID 三种形式：位置式 / 增量式 / 双PD（源自知识库 模块/PID.md）
  *          速度环用增量式 PID（5 ms 周期），转向环用双PD（10 ms 周期）
  * @author  sdadz-luo
  *
  * 所有增益均按「每次调用」计，与调用周期绑定：换周期须换算，否则积分/微分强度会变。
  */

/* 绝对值：不引 <math.h>，参数须为无副作用的表达式（宏会求值两次） */
#define PID_ABS(x)      ((x) < 0.0f ? -(x) : (x))

/* ---------------- 位置式 PID ---------------- */
typedef struct
{
    /* 可调参数 */
    float kp, ki, kd;       /* 比例 / 积分 / 微分增益 */
    float i_limit;          /* 积分限幅（绝对值），<= 0 表示不限 */
    float out_limit;        /* 输出限幅（对称），<= 0 表示不限 */
    float dead;             /* 积分死区：|err| <= dead 时停止积分，<= 0 表示不启用 */
    /* 内部状态——外部只读，勿手动修改 */
    float err, err_last;
    float integral;
    float out;
} pid_pos_t;

void  pid_pos_init(pid_pos_t *p, float kp, float ki, float kd,
                   float i_limit, float out_limit, float dead);
void  pid_pos_reset(pid_pos_t *p);
float pid_pos_calc(pid_pos_t *p, float target, float now);

/* ---------------- 增量式 PID ---------------- */
typedef struct
{
    float kp, ki, kd;
    float out_limit;        /* 输出（如 PWM 占空比）限幅，<= 0 表示不限 */
    float dead;             /* 误差死区：|err| <= dead 时保持上次输出，<= 0 表示不启用 */
    /* 内部状态 */
    float err, err_last, err_last2;
    float out;
} pid_inc_t;

void  pid_inc_init(pid_inc_t *p, float kp, float ki, float kd,
                   float out_limit, float dead);
void  pid_inc_reset(pid_inc_t *p);
float pid_inc_calc(pid_inc_t *p, float target, float now);

/* ---------------- 双PD（非线性 PD + 测量值微分）---------------- */
typedef struct
{
    float kp;               /* 线性比例 */
    float kp2;              /* 非线性比例，作用于 err*|err| */
    float kd;               /* 误差微分 */
    float kd2;              /* 测量值微分（如陀螺仪角速度），独立输入 */
    float err_limit;        /* 非线性项的误差限幅（绝对值），<= 0 表示不限 */
    float out_limit;
    float dead;             /* 死区：|err| <= dead 时只保留 kd2 阻尼项 */
    /* 内部状态 */
    float err, err_last;
    float out;
} pid_dual_t;

void  pid_dual_init(pid_dual_t *p, float kp, float kp2, float kd, float kd2,
                    float err_limit, float out_limit, float dead);
void  pid_dual_reset(pid_dual_t *p);

/**
 * @brief  双PD 计算
 * @param  p          实例
 * @param  err        当前偏差（传感器直接给出的偏差量，如归一化横偏）
 * @param  d_measure  被测物理量的微分，独立输入（如陀螺仪角速度，安装轴由标定确定）
 * @return 控制量
 */
float pid_dual_calc(pid_dual_t *p, float err, float d_measure);

#endif /* PID_H */
