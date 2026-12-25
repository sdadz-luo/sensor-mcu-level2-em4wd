/**
  * @file    ctrl.c
  * @brief   控制层：四轮增量式速度 PID（5 ms）、双PD 转向（10 ms）、元素状态机与保护
  *          速度统一为真实速度 m/s（float，计算不舍入）；电机/编码器方向在各自驱动标定
  * @author  sdadz-luo
  */

#include "headline.h"

#define CTRL_WHEEL_COUNT 4U /* 下标顺序同 MotorId / EncoderId（FL/FR/BL/BR） */

/* ---- 装车左右归属：物理位置装车后按实车改写；方向标定在 motor.c / encoder.c ---- */
typedef enum
{
    CTRL_SIDE_LEFT = 0,
    CTRL_SIDE_RIGHT
} CtrlWheelSide;

static const uint8_t s_wheel_side[CTRL_WHEEL_COUNT] = {
    CTRL_SIDE_LEFT, CTRL_SIDE_RIGHT, CTRL_SIDE_LEFT, CTRL_SIDE_RIGHT
};

/* ---- 基础速度三档物理加速度（m/s²）----
   5 ms 每拍增量 = 加速度 × CTRL_SPEED_TICK_S（起步 0.005、运行加速 0.01025、减速 0.0257 m/s/拍，
   起步最缓、运行加速居中、减速最快）；计算不舍入，显示由屏幕按两位小数格式化 */
#define CTRL_SPEED_TICK_S      0.005f
#define CTRL_START_ACCEL_MPS2  1.0f  /* 起步：到 1 m/s 约 1 s */
#define CTRL_RUN_ACCEL_MPS2    2.05f /* 运行中元素切换/恢复加速 */
#define CTRL_DECEL_ACCEL_MPS2  5.14f /* 减速统一用该档 */

/* ---- 赛道元素检测（10 ms 拍；阈值/拍数待实车标定）---- */
#define CTRL_TURN_ERR_ENTER     0.70f /* |err| 连续达到则进直角弯 */
#define CTRL_TURN_ERR_EXIT      0.45f /* |err| 连续低于则回直道（迟滞带防抖） */
#define CTRL_TURN_CONFIRM_TICKS 5U    /* 连续确认 5 拍 = 50 ms */

/* ---- 电磁失效与陀螺轴 ---- */
#define CTRL_EM_INVALID_STOP_TICKS 10U /* 连续无效 10 拍（100 ms）→ 基础目标 0 */
#define CTRL_GYRO_Z_AXIS           2U  /* 陀螺输出数组下标（z 轴，装车标定） */

/* 外部目标硬限幅（遥控/定距跟随）：±1.80 m/s（1800 mm/s） */
#define CTRL_EXTERNAL_MAX_MPS 1.80f

/* 仅 TIM6 控制中断在运行态读写；菜单/停车态中断跳过本模块并输出 PWM 0 */
static CtrlDebug s_ctrl_debug; /* 主循环经 ctrl_get_debug 临界区拷贝 */
static pid_inc_t s_speed_pid[CTRL_WHEEL_COUNT];
static pid_dual_t s_steer_pid;

/* 一侧基础速度状态（m/s，float 不舍入）；按物理加速度步进靠近目标 */
typedef struct
{
    float now_mps;
    float goal_mps;
} CtrlBaseSpeed;

static CtrlBaseSpeed s_base_left;
static CtrlBaseSpeed s_base_right;
static CtrlBaseSpeed s_ext_left;   /* 外部目标模式（遥控/定距跟随）左右侧基础速度 */
static CtrlBaseSpeed s_ext_right;
static float s_steer_diff_mps; /* 转向差速 Δv（m/s） */
static bool s_launching;       /* 起步阶段：到速前用起步档 */
static bool s_ext_launching;   /* 外部目标模式起步阶段 */

static volatile TrackElement s_element; /* 当前元素（主循环可读） */
static uint8_t s_turn_enter_cnt;
static uint8_t s_turn_exit_cnt;
static uint8_t s_em_invalid_cnt;
static bool s_fail_safe; /* 电磁持续失效降速（基础目标 0） */

/* 按物理加速度步进基础速度：上升按起步/运行加速档，下降用减速档，到位钳住不超调 */
static void ctrl_step_base(CtrlBaseSpeed *base, bool launching)
{
    float step;

    if (base->now_mps < base->goal_mps)
    {
        if (launching)
        {
            step = CTRL_START_ACCEL_MPS2 * CTRL_SPEED_TICK_S;
        }
        else
        {
            step = CTRL_RUN_ACCEL_MPS2 * CTRL_SPEED_TICK_S;
        }
        base->now_mps += step;
        if (base->now_mps > base->goal_mps) base->now_mps = base->goal_mps;
    }
    else if (base->now_mps > base->goal_mps)
    {
        step = CTRL_DECEL_ACCEL_MPS2 * CTRL_SPEED_TICK_S;
        base->now_mps -= step;
        if (base->now_mps < base->goal_mps) base->now_mps = base->goal_mps;
    }
}

/* 写基础目标（仅在控制中断上下文或 APP_MODE_IDLE 的非运行态调用） */
static void ctrl_set_base_goal(float left_mps, float right_mps)
{
    s_base_left.goal_mps = left_mps;
    s_base_right.goal_mps = right_mps;
}

/* 按元素/失效标志设基础目标：直道巡航、其余元素弯道，失效降速为 0 */
static void ctrl_apply_element_speed(void)
{
    float base_mps = 0.0f;

    if (!s_fail_safe)
    {
        if (s_element == TRACK_STRAIGHT)
        {
            base_mps = g_app_params.cruise_speed_mps;
        }
        else
        {
            base_mps = g_app_params.turn_speed_mps;
        }
    }
    ctrl_set_base_goal(base_mps, base_mps);
}

/* 复位两环 PID、步进/差速/失效保护状态（每次进入运行态前调用） */
static void ctrl_reset_runtime(void)
{
    uint8_t i;

    for (i = 0U; i < CTRL_WHEEL_COUNT; i++)
    {
        pid_inc_reset(&s_speed_pid[i]);
    }
    pid_dual_reset(&s_steer_pid);
    s_base_left.now_mps = 0.0f;
    s_base_left.goal_mps = 0.0f;
    s_base_right.now_mps = 0.0f;
    s_base_right.goal_mps = 0.0f;
    s_ext_left.now_mps = 0.0f;
    s_ext_left.goal_mps = 0.0f;
    s_ext_right.now_mps = 0.0f;
    s_ext_right.goal_mps = 0.0f;
    s_ext_launching = true;
    s_steer_diff_mps = 0.0f;
    s_turn_enter_cnt = 0U;
    s_turn_exit_cnt = 0U;
    s_em_invalid_cnt = 0U;
    s_fail_safe = false;
    s_ctrl_debug.steer_output_mps = 0.0f;
}

/* 左右实测速度（同侧两轮平均，m/s）写诊断快照 */
static void ctrl_update_measured_speed_debug(void)
{
    uint8_t i;
    float left_sum = 0.0f;
    float right_sum = 0.0f;
    uint8_t left_count = 0U;
    uint8_t right_count = 0U;

    for (i = 0U; i < CTRL_WHEEL_COUNT; i++)
    {
        float speed = encoder_get_speed_mps((EncoderId)i);

        if (s_wheel_side[i] == CTRL_SIDE_LEFT)
        {
            left_sum += speed;
            left_count++;
        }
        else
        {
            right_sum += speed;
            right_count++;
        }
    }
    if (left_count > 0U)
    {
        s_ctrl_debug.left_speed_mps = left_sum / (float)left_count;
    }
    else
    {
        s_ctrl_debug.left_speed_mps = 0.0f;
    }
    if (right_count > 0U)
    {
        s_ctrl_debug.right_speed_mps = right_sum / (float)right_count;
    }
    else
    {
        s_ctrl_debug.right_speed_mps = 0.0f;
    }
}

/* 按左右侧目标速度驱动四轮增量式 PID 并更新诊断快照（循迹/外部目标共用） */
static void ctrl_drive_wheels(float left_target_mps, float right_target_mps)
{
    uint8_t i;

    for (i = 0U; i < CTRL_WHEEL_COUNT; i++)
    {
        float target_mps;
        float feedback_mps = encoder_get_speed_mps((EncoderId)i);
        int32_t pwm;

        if (s_wheel_side[i] == CTRL_SIDE_LEFT)
        {
            target_mps = left_target_mps;
        }
        else
        {
            target_mps = right_target_mps;
        }
        pwm = (int32_t)pid_inc_calc(&s_speed_pid[i], target_mps, feedback_mps);
        motor_set_pwm((MotorId)i, pwm);
    }

    s_ctrl_debug.left_target_mps = left_target_mps;
    s_ctrl_debug.right_target_mps = right_target_mps;
    ctrl_update_measured_speed_debug();
}

/* 外部目标（遥控/定距跟随）基础速度步进：支持负目标（倒退）——
   沿当前运动方向继续加速用起步/运行加速档，减速、过零换向用减速档 */
static void ctrl_step_external(CtrlBaseSpeed *base, bool launching)
{
    float diff = base->goal_mps - base->now_mps;
    float step;

    if (diff == 0.0f) return;

    if ((base->now_mps == 0.0f) || ((base->now_mps > 0.0f) == (diff > 0.0f)))
    {
        if (launching)
        {
            step = CTRL_START_ACCEL_MPS2 * CTRL_SPEED_TICK_S;
        }
        else
        {
            step = CTRL_RUN_ACCEL_MPS2 * CTRL_SPEED_TICK_S;
        }
    }
    else
    {
        step = CTRL_DECEL_ACCEL_MPS2 * CTRL_SPEED_TICK_S;
    }

    if (diff > 0.0f)
    {
        base->now_mps += step;
        if (base->now_mps > base->goal_mps) base->now_mps = base->goal_mps;
    }
    else
    {
        base->now_mps -= step;
        if (base->now_mps < base->goal_mps) base->now_mps = base->goal_mps;
    }
}

/* 按对称限幅限制速度（m/s） */
static float ctrl_clamp_mps(float value, float limit)
{
    if (value > limit) return limit;
    if (value < -limit) return -limit;
    return value;
}

/* 元素状态机（10 ms 拍）：直道↔直角弯，连续确认 + 迟滞；
   圆环/坡道识别与处理延后，当前不自动进入 */
static void ctrl_update_element(float err)
{
    float abs_err = pid_abs(err);
    TrackElement next = s_element;

    switch (s_element)
    {
        case TRACK_STRAIGHT:
            s_turn_exit_cnt = 0U;
            if (abs_err >= CTRL_TURN_ERR_ENTER)
            {
                s_turn_enter_cnt++;
                if (s_turn_enter_cnt >= CTRL_TURN_CONFIRM_TICKS)
                {
                    next = TRACK_SHARP_TURN;
                    s_turn_enter_cnt = 0U;
                }
            }
            else
            {
                s_turn_enter_cnt = 0U;
            }
            break;

        case TRACK_SHARP_TURN:
            s_turn_enter_cnt = 0U;
            if (abs_err <= CTRL_TURN_ERR_EXIT)
            {
                s_turn_exit_cnt++;
                if (s_turn_exit_cnt >= CTRL_TURN_CONFIRM_TICKS)
                {
                    next = TRACK_STRAIGHT;
                    s_turn_exit_cnt = 0U;
                }
            }
            else
            {
                s_turn_exit_cnt = 0U;
            }
            break;

        default:
            /* TRACK_ROUNDABOUT / TRACK_SLOPE：延后，当前不自动进入 */
            break;
    }

    if (next != s_element)
    {
        s_element = next;
        ctrl_apply_element_speed();
    }
}

void ctrl_init(void)
{
    uint8_t i;

    memset(&s_ctrl_debug, 0, sizeof(s_ctrl_debug));

    pid_dual_init(&s_steer_pid,
                  g_app_params.steer_kp, g_app_params.steer_kp2,
                  g_app_params.steer_kd, g_app_params.steer_kd2,
                  g_app_params.steer_err_limit, g_app_params.steer_out_limit,
                  g_app_params.steer_dead);
    for (i = 0U; i < CTRL_WHEEL_COUNT; i++)
    {
        pid_inc_init(&s_speed_pid[i],
                     g_app_params.speed_kp, g_app_params.speed_ki, g_app_params.speed_kd,
                     g_app_params.speed_out_limit, g_app_params.speed_dead);
    }

    s_element = TRACK_STRAIGHT;
    ctrl_reset_runtime();      /* 清步进/差速/保护计数，当前基础速度从 0 起步 */
    s_launching = true;        /* 本次发车处于起步阶段：用最缓起步步长，到速后切运行加速步长 */
    ctrl_apply_element_speed(); /* 按元素与 g_app_params 当前值设基础目标 */
    s_ctrl_debug.track_element = (float)s_element;
}

void ctrl_speed_update(void)
{
    bool launching = s_launching;
    float left_target_mps;
    float right_target_mps;

    ctrl_step_base(&s_base_left, launching);
    ctrl_step_base(&s_base_right, launching);

    /* 起步阶段结束条件：存在正目标且两侧基础速度都已达到目标（到速后改用运行加速步进） */
    if (s_launching &&
        ((s_base_left.goal_mps > 0.0f) || (s_base_right.goal_mps > 0.0f)) &&
        (s_base_left.now_mps >= s_base_left.goal_mps) &&
        (s_base_right.now_mps >= s_base_right.goal_mps))
    {
        s_launching = false;
    }

    /* 左右轮目标 = 基础速度 ± 转向差速（m/s，float 不舍入） */
    left_target_mps = s_base_left.now_mps - s_steer_diff_mps;
    right_target_mps = s_base_right.now_mps + s_steer_diff_mps;

    ctrl_drive_wheels(left_target_mps, right_target_mps);
}

void ctrl_set_external_target(float left_mps, float right_mps)
{
    uint32_t primask;

    left_mps = ctrl_clamp_mps(left_mps, CTRL_EXTERNAL_MAX_MPS);
    right_mps = ctrl_clamp_mps(right_mps, CTRL_EXTERNAL_MAX_MPS);

    /* 与 TIM6 中断的 ctrl_speed_update_external 共享目标，短临界区保证成对更新 */
    primask = __get_PRIMASK();
    __disable_irq();
    s_ext_left.goal_mps = left_mps;
    s_ext_right.goal_mps = right_mps;
    __set_PRIMASK(primask);
}

void ctrl_speed_update_external(void)
{
    bool launching = s_ext_launching;

    ctrl_step_external(&s_ext_left, launching);
    ctrl_step_external(&s_ext_right, launching);

    /* 起步阶段结束条件：存在非零目标且两侧基础速度都到达目标 */
    if (s_ext_launching &&
        ((s_ext_left.goal_mps != 0.0f) || (s_ext_right.goal_mps != 0.0f)) &&
        (s_ext_left.now_mps == s_ext_left.goal_mps) &&
        (s_ext_right.now_mps == s_ext_right.goal_mps))
    {
        s_ext_launching = false;
    }

    ctrl_drive_wheels(s_ext_left.now_mps, s_ext_right.now_mps);
}

void ctrl_steer_update(void)
{
    float gyro_z_dps = 0.0f;
    float err;
    float steer_calc_mps;

    /* 双PD 增益/限幅/死区已在 ctrl_init() 从 g_app_params 载入，运行期不变；输出为 m/s */
    /* IMU 未就绪或读失败按 0 角速度继续（双PD 退化为误差 PD），不阻塞转向环 */
    if (imu963ra_is_ready())
    {
        float acc_g[3];
        float gyro_dps[3];

        if (imu963ra_read(acc_g, gyro_dps))
        {
            gyro_z_dps = gyro_dps[CTRL_GYRO_Z_AXIS];
        }
    }

    if (!em_track_is_valid())
    {
        /* 横偏不可信：差速清零并复位双PD（避免恢复瞬间微分冲击），不把 0 当正常居中 */
        s_steer_diff_mps = 0.0f;
        pid_dual_reset(&s_steer_pid);
        if (s_em_invalid_cnt < CTRL_EM_INVALID_STOP_TICKS)
        {
            s_em_invalid_cnt++;
            if (s_em_invalid_cnt >= CTRL_EM_INVALID_STOP_TICKS)
            {
                s_fail_safe = true;
                ctrl_apply_element_speed();
            }
        }
        s_ctrl_debug.track_error = 0.0f;
        s_ctrl_debug.gyro_z_dps = gyro_z_dps;
        s_ctrl_debug.steer_output_mps = 0.0f;
        s_ctrl_debug.track_element = (float)s_element;
        return;
    }

    /* 采样恢复：清失效计数；若曾进入失效降速则恢复当前元素速度（步长限速回升） */
    s_em_invalid_cnt = 0U;
    if (s_fail_safe)
    {
        s_fail_safe = false;
        ctrl_apply_element_speed();
    }

    err = em_track_get_error();
    ctrl_update_element(err);

    steer_calc_mps = pid_dual_calc(&s_steer_pid, err, gyro_z_dps);
    /* 差速直接使用 m/s 浮点值，不舍入：左右轮目标 = 基础速度 ± 差速 Δv */
    s_steer_diff_mps = steer_calc_mps;

    s_ctrl_debug.track_error = err;
    s_ctrl_debug.gyro_z_dps = gyro_z_dps;
    s_ctrl_debug.steer_output_mps = s_steer_diff_mps;
    s_ctrl_debug.track_element = (float)s_element;
}

void ctrl_get_debug(CtrlDebug *out)
{
    uint32_t primask;

    primask = __get_PRIMASK();
    __disable_irq();
    *out = s_ctrl_debug;
    __set_PRIMASK(primask);
}
