/**
  * @file    ctrl.c
  * @brief   控制层：四轮增量式速度 PID（5 ms）、双PD 转向（10 ms）、元素状态机与保护
  *          速度统一为整数脉冲/5 ms；电机/编码器方向在各自驱动标定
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

/* ---- 基础速度整数步进（脉冲/5 ms）----
   编码器为整型脉冲，目标也保持整数：每拍累加分子，满 20 拍才 ±1 脉冲。
   平均步长（≈1.0 / 2.05 / 5.14 m/s²；1 脉冲/5 ms ≈0.03424 m/s）：
   起步最缓、运行加速居中、减速最快 */
#define CTRL_SPEED_STEP_PERIOD       20U
#define CTRL_START_SPEED_STEP_UNITS  3U  /* 3/20 ≈0.15 脉冲/拍，到 1 m/s≈29 脉冲约 1 s */
#define CTRL_RUN_ACCEL_STEP_UNITS    6U  /* 6/20 =0.30 脉冲/拍 */
#define CTRL_DECEL_STEP_UNITS        15U /* 15/20=0.75 脉冲/拍 */

/* ---- 赛道元素检测（10 ms 拍；阈值/拍数待实车标定）---- */
#define CTRL_TURN_ERR_ENTER     0.70f /* |err| 连续达到则进直角弯 */
#define CTRL_TURN_ERR_EXIT      0.45f /* |err| 连续低于则回直道（迟滞带防抖） */
#define CTRL_TURN_CONFIRM_TICKS 5U    /* 连续确认 5 拍 = 50 ms */

/* ---- 电磁失效与陀螺轴 ---- */
#define CTRL_EM_INVALID_STOP_TICKS 10U /* 连续无效 10 拍（100 ms）→ 基础目标 0 */
#define CTRL_GYRO_Z_AXIS           2U  /* 陀螺输出数组下标（z 轴，装车标定） */

/* ---- 逐轮堵转保护（5 ms 拍；阈值单位脉冲/5 ms）----
   目标>9（≈0.31 m/s）、实测<1.5（≈0.05 m/s）、PID 输出>30% 满幅连续 80 拍（400 ms）
   → 该轮 PWM×0.3 保持 200 拍（1 s） */
#define CTRL_STALL_DERATE_FACTOR     0.3f
#define CTRL_STALL_TARGET_MIN_PULSE  9.0f
#define CTRL_STALL_FEEDBACK_MAX_PULSE 1.5f
#define CTRL_STALL_PWM_MIN           (CTRL_STALL_DERATE_FACTOR * (float)MOTOR_PWM_MAX)
#define CTRL_STALL_TRIGGER_TICKS     80U
#define CTRL_STALL_DERATE_TICKS      200U

/* 仅 TIM6 控制中断在运行态读写；菜单/停车态中断跳过本模块并输出 PWM 0 */
static CtrlDebug s_ctrl_debug; /* 主循环经 ctrl_get_debug 临界区拷贝 */
static pid_inc_t s_speed_pid[CTRL_WHEEL_COUNT];
static pid_dual_t s_steer_pid;

/* 一侧基础速度状态（整数脉冲/5 ms）；ramp_acc/ramp_dir 做整数分频步进 */
typedef struct
{
    int32_t now_pulse;
    int32_t goal_pulse;
    uint16_t ramp_acc; /* 0..CTRL_SPEED_STEP_PERIOD-1 */
    int8_t ramp_dir;   /* +1 上升 / -1 下降 / 0 静止 */
} CtrlBasePulse;

static CtrlBasePulse s_base_left;
static CtrlBasePulse s_base_right;
static int32_t s_steer_diff_pulse; /* 转向差速 Δv（整数脉冲/5 ms） */
static bool s_launching;           /* 起步阶段：到速前用起步档 */

static volatile TrackElement s_element; /* 当前元素（主循环可读） */
static uint8_t s_turn_enter_cnt;
static uint8_t s_turn_exit_cnt;
static uint8_t s_em_invalid_cnt;
static bool s_fail_safe; /* 电磁持续失效降速（基础目标 0） */

static uint16_t s_stall_cnt[CTRL_WHEEL_COUNT];  /* 满足堵转判据的连续拍数 */
static uint16_t s_derate_cnt[CTRL_WHEEL_COUNT]; /* 降额剩余拍数 */

/* 浮点转角速/差速四舍五入为整数脉冲（0.5 远离零） */
static int32_t ctrl_round_pulse(float value)
{
    return (int32_t)((value >= 0.0f) ? (value + 0.5f) : (value - 0.5f));
}

/* 整数分频步进：满 20 拍才让整数目标 ±1 脉冲；上升按起步/运行加速档，下降用减速档 */
static void ctrl_step_base(CtrlBasePulse *base, bool launching)
{
    uint16_t step = launching ? CTRL_START_SPEED_STEP_UNITS : CTRL_RUN_ACCEL_STEP_UNITS;
    int8_t dir = 0;

    if (base->now_pulse < base->goal_pulse) dir = 1;
    else if (base->now_pulse > base->goal_pulse)
    {
        dir = -1;
        step = CTRL_DECEL_STEP_UNITS;
    }

    if (dir == 0)
    {
        base->ramp_acc = 0U;
        base->ramp_dir = 0;
        return;
    }
    if (base->ramp_dir != dir)
    {
        base->ramp_dir = dir;
        base->ramp_acc = 0U;
    }
    base->ramp_acc = (uint16_t)(base->ramp_acc + step);
    if (base->ramp_acc >= CTRL_SPEED_STEP_PERIOD)
    {
        base->ramp_acc = (uint16_t)(base->ramp_acc - CTRL_SPEED_STEP_PERIOD);
        base->now_pulse += (int32_t)dir;
    }
}

/* 写基础目标（仅在控制中断上下文或 g_app_running=false 的非运行态调用） */
static void ctrl_set_base_goal(int32_t left_pulse, int32_t right_pulse)
{
    s_base_left.goal_pulse = left_pulse;
    s_base_right.goal_pulse = right_pulse;
}

/* 按元素/失效标志设基础目标：直道巡航、其余元素弯道，失效降速为 0 */
static void ctrl_apply_element_speed(void)
{
    int32_t base_pulse = 0;

    if (!s_fail_safe)
    {
        base_pulse = (int32_t)((s_element == TRACK_STRAIGHT) ? g_app_params.cruise_speed_pulse
                                                             : g_app_params.turn_speed_pulse);
    }
    ctrl_set_base_goal(base_pulse, base_pulse);
}

/* 复位两环 PID、步进/差速/起步保护状态（每次进入运行态前调用） */
static void ctrl_reset_runtime(void)
{
    uint8_t i;

    for (i = 0U; i < CTRL_WHEEL_COUNT; i++)
    {
        pid_inc_reset(&s_speed_pid[i]);
        s_stall_cnt[i] = 0U;
        s_derate_cnt[i] = 0U;
    }
    pid_dual_reset(&s_steer_pid);
    s_base_left.now_pulse = 0;
    s_base_left.goal_pulse = 0;
    s_base_left.ramp_acc = 0U;
    s_base_left.ramp_dir = 0;
    s_base_right.now_pulse = 0;
    s_base_right.goal_pulse = 0;
    s_base_right.ramp_acc = 0U;
    s_base_right.ramp_dir = 0;
    s_steer_diff_pulse = 0;
    s_turn_enter_cnt = 0U;
    s_turn_exit_cnt = 0U;
    s_em_invalid_cnt = 0U;
    s_fail_safe = false;
    s_ctrl_debug.steer_output_pulse = 0.0f;
}

/* 左右实测速度（同侧两轮平均，脉冲/5 ms）写诊断快照 */
static void ctrl_update_measured_speed_debug(void)
{
    uint8_t i;
    float left_sum = 0.0f;
    float right_sum = 0.0f;
    uint8_t left_count = 0U;
    uint8_t right_count = 0U;

    for (i = 0U; i < CTRL_WHEEL_COUNT; i++)
    {
        float delta = (float)encoder_get_delta((EncoderId)i);

        if (s_wheel_side[i] == CTRL_SIDE_LEFT)
        {
            left_sum += delta;
            left_count++;
        }
        else
        {
            right_sum += delta;
            right_count++;
        }
    }
    s_ctrl_debug.left_speed_pulse = (left_count > 0U) ? (left_sum / (float)left_count) : 0.0f;
    s_ctrl_debug.right_speed_pulse = (right_count > 0U) ? (right_sum / (float)right_count) : 0.0f;
}

/* 元素状态机（10 ms 拍）：直道↔直角弯，连续确认 + 迟滞；圆环/坡道判据待实测数据 */
static void ctrl_update_element(float err)
{
    float abs_err = PID_ABS(err);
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
            /* TRACK_ROUNDABOUT / TRACK_SLOPE：首版不自动进入 */
            break;
    }

    if (next != s_element)
    {
        s_element = next;
        ctrl_apply_element_speed();
    }
}

/* 逐轮堵转判据/降额：返回本拍 PWM 缩放（1.0 正常、0.3 降额） */
static float ctrl_stall_apply(uint8_t wheel, float target_pulse, float feedback_pulse, float pwm)
{
    if (s_derate_cnt[wheel] > 0U)
    {
        s_derate_cnt[wheel]--;
        return CTRL_STALL_DERATE_FACTOR;
    }

    if ((PID_ABS(target_pulse) > CTRL_STALL_TARGET_MIN_PULSE)
        && (PID_ABS(feedback_pulse) < CTRL_STALL_FEEDBACK_MAX_PULSE)
        && (PID_ABS(pwm) > CTRL_STALL_PWM_MIN))
    {
        s_stall_cnt[wheel]++;
        if (s_stall_cnt[wheel] >= CTRL_STALL_TRIGGER_TICKS)
        {
            s_stall_cnt[wheel] = 0U;
            s_derate_cnt[wheel] = CTRL_STALL_DERATE_TICKS;
            return CTRL_STALL_DERATE_FACTOR;
        }
    }
    else
    {
        s_stall_cnt[wheel] = 0U;
    }
    return 1.0f;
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
    uint8_t i;
    bool launching = s_launching;
    int32_t left_target_pulse;
    int32_t right_target_pulse;

    ctrl_step_base(&s_base_left, launching);
    ctrl_step_base(&s_base_right, launching);

    /* 起步阶段结束条件：存在正目标且两侧基础速度都已达到目标（到速后改用运行加速步进） */
    if (s_launching &&
        ((s_base_left.goal_pulse > 0) || (s_base_right.goal_pulse > 0)) &&
        (s_base_left.now_pulse >= s_base_left.goal_pulse) &&
        (s_base_right.now_pulse >= s_base_right.goal_pulse))
    {
        s_launching = false;
    }

    /* 基础目标为整数脉冲，转向差速在输出端已取整，左右轮目标仍为整数脉冲 */
    left_target_pulse = s_base_left.now_pulse - s_steer_diff_pulse;
    right_target_pulse = s_base_right.now_pulse + s_steer_diff_pulse;

    for (i = 0U; i < CTRL_WHEEL_COUNT; i++)
    {
        int32_t target_pulse = (s_wheel_side[i] == CTRL_SIDE_LEFT) ? left_target_pulse
                                                                    : right_target_pulse;
        float delta = (float)encoder_get_delta((EncoderId)i);
        float pwm;
        float scale;

        pwm = pid_inc_calc(&s_speed_pid[i], (float)target_pulse, delta);
        scale = ctrl_stall_apply(i, (float)target_pulse, delta, pwm);
        motor_set_pwm((MotorId)i, pwm * scale);
    }

    s_ctrl_debug.left_target_pulse = (float)left_target_pulse;
    s_ctrl_debug.right_target_pulse = (float)right_target_pulse;
    ctrl_update_measured_speed_debug();
}

void ctrl_steer_update(void)
{
    float gyro_z_dps = 0.0f;
    float err;
    float steer_calc_pulse;

    /* 双PD 增益/限幅/死区已在 ctrl_init() 从 g_app_params 载入，运行期不变 */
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
        s_steer_diff_pulse = 0;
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
        s_ctrl_debug.steer_output_pulse = 0.0f;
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

    steer_calc_pulse = pid_dual_calc(&s_steer_pid, err, gyro_z_dps);
    /* 差速取整为整数脉冲：左右轮最终目标 = 整数基础速度 ± 整数差速，均为整型期望 */
    s_steer_diff_pulse = ctrl_round_pulse(steer_calc_pulse);

    s_ctrl_debug.track_error = err;
    s_ctrl_debug.gyro_z_dps = gyro_z_dps;
    s_ctrl_debug.steer_output_pulse = (float)s_steer_diff_pulse;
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
