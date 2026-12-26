/**
  * @file    pid.c
  * @brief   PID 三种形式：位置式 / 增量式 / 双PD（源自知识库 模块/PID.md）
  * @author  sdadz-luo
  */

#include "headline.h"

/* ============================================================
 *  位置式 PID
 * ============================================================ */
void pid_pos_init(pid_pos_t *p, float kp, float ki, float kd, float kd2,
                  float i_limit, float out_limit, float dead)
{
    p->kp        = kp;
    p->ki        = ki;
    p->kd        = kd;
    p->kd2       = kd2;
    p->i_limit   = i_limit;
    p->out_limit = out_limit;
    p->dead      = dead;
    pid_pos_reset(p);
}

void pid_pos_reset(pid_pos_t *p)
{
    p->err      = 0.0f;
    p->err_last = 0.0f;
    p->integral = 0.0f;
    p->out      = 0.0f;
}

float pid_pos_calc(pid_pos_t *p, float err, float d_measure)
{
    float d_err;
    float i_prev;

    p->err_last = p->err;
    p->err      = err;
    d_err       = p->err - p->err_last;

    /* 积分累加：死区内不累加，避免小误差下缓慢积到饱和 */
    i_prev = p->integral;
    if ((p->dead <= 0.0f) || (pid_abs(p->err) > p->dead)) {
        p->integral += p->err;

        if (p->i_limit > 0.0f) {
            if (p->integral >  p->i_limit) p->integral =  p->i_limit;
            if (p->integral < -p->i_limit) p->integral = -p->i_limit;
        }
    }

    p->out = p->kp * p->err + p->ki * p->integral
           + p->kd * d_err + p->kd2 * d_measure;

    /* 抗积分饱和：输出已饱和且误差方向未反转时，回退本次积分。
     * 缺这一步的话，饱和期间积分会持续累积，误差反向时要等很久才退得出饱和。
     * 回退是「恢复累加前的值」而非「减去 err」：i_limit 生效时本拍可能只累加了
     * 一部分甚至为 0，减 err 会把积分推到钳位值之外 */
    if (p->out_limit > 0.0f) {
        if (((p->out > p->out_limit) && (p->err > 0.0f)) ||
            ((p->out < -p->out_limit) && (p->err < 0.0f))) {
            p->integral = i_prev;
            p->out = p->kp * p->err + p->ki * p->integral
                   + p->kd * d_err + p->kd2 * d_measure;
        }

        if (p->out >  p->out_limit) p->out =  p->out_limit;
        if (p->out < -p->out_limit) p->out = -p->out_limit;
    }

    return p->out;
}

/* ============================================================
 *  增量式 PID
 * ============================================================ */
void pid_inc_init(pid_inc_t *p, float kp, float ki, float kd,
                  float out_limit, float dead)
{
    p->kp        = kp;
    p->ki        = ki;
    p->kd        = kd;
    p->out_limit = out_limit;
    p->dead      = dead;
    pid_inc_reset(p);
}

void pid_inc_reset(pid_inc_t *p)
{
    p->err       = 0.0f;
    p->err_last  = 0.0f;
    p->err_last2 = 0.0f;
    p->out       = 0.0f;
}

float pid_inc_calc(pid_inc_t *p, float target, float now)
{
    float d_out;

    p->err_last2 = p->err_last;
    p->err_last  = p->err;
    p->err       = target - now;

    /* 死区：进入死区后不再调节，保持上次输出。
     * 增量式靠累加消静差，死区只用来抑制执行器在目标附近的反复抖动 */
    if (p->dead > 0.0f && pid_abs(p->err) <= p->dead) {
        return p->out;
    }

    /* 增量 = Kp*(e-e1) + Ki*e + Kd*(e-2e1+e2) */
    d_out = p->kp * (p->err - p->err_last)
          + p->ki * p->err
          + p->kd * (p->err - 2.0f * p->err_last + p->err_last2);

    p->out += d_out;

    /* 增量式的输出限幅同时起抗饱和作用：限幅后误差反向，增量可立即把输出拉回，
     * 不会像积分型控制器那样深度饱和（所以增量式不需要独立的积分限幅） */
    if (p->out_limit > 0.0f) {
        if (p->out >  p->out_limit) p->out =  p->out_limit;
        if (p->out < -p->out_limit) p->out = -p->out_limit;
    }

    return p->out;
}

/* ============================================================
 *  双PD —— 非线性 PD + 测量值微分
 * ============================================================ */
void pid_dual_init(pid_dual_t *p, float kp, float kp2, float kd, float kd2,
                   float err_limit, float out_limit, float dead)
{
    p->kp        = kp;
    p->kp2       = kp2;
    p->kd        = kd;
    p->kd2       = kd2;
    p->err_limit = err_limit;
    p->out_limit = out_limit;
    p->dead      = dead;
    pid_dual_reset(p);
}

void pid_dual_reset(pid_dual_t *p)
{
    p->err      = 0.0f;
    p->err_last = 0.0f;
    p->out      = 0.0f;
}

float pid_dual_calc(pid_dual_t *p, float err, float d_measure)
{
    float e;

    p->err_last = p->err;
    p->err      = err;

    /* 误差限幅：限幅后的 e 同时进比例项与非线性项，等效增益 kp + kp2*|e|
     * 因此有界（微分项用未限幅的 err，不受此限）；kp2 非零时必须设 err_limit */
    e = p->err;
    if (p->err_limit > 0.0f) {
        if (e >  p->err_limit) e =  p->err_limit;
        if (e < -p->err_limit) e = -p->err_limit;
    }

    if (p->dead > 0.0f && pid_abs(p->err) <= p->dead) {
        /* 死区内去掉比例项，只留测量值微分做阻尼 */
        p->out = p->kd2 * d_measure;
    } else {
        p->out = p->kp  * e                              /* 线性比例 */
               + p->kp2 * e * pid_abs(e)                 /* 非线性比例：大误差额外加强 */
               + p->kd  * (p->err - p->err_last)         /* 误差微分 */
               + p->kd2 * d_measure;                     /* 测量值微分（角速度直接测量） */
    }

    if (p->out_limit > 0.0f) {
        if (p->out >  p->out_limit) p->out =  p->out_limit;
        if (p->out < -p->out_limit) p->out = -p->out_limit;
    }

    return p->out;
}
