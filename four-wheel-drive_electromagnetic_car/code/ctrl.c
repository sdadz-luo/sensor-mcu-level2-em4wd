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

/* ---- 赛道元素检测（10 ms 拍，方案 C 线圈布局）----
   阈值/距离/转角取自 g_app_params（app_params.c 的 APP_DEFAULT_* 默认值，不进菜单/Flash），
   装车后按实测标定。左右向对给循迹 err（不反号；中间对 ±22 mm 单调区约 ±7.8 cm），前后向对给元素占比 element_ratio
   （直道≈0，横过车道的导线靠近时增大）、左右不平衡度 element_imbalance=|CH0−CH3|/(CH0+CH3) 与有符号差 element_side：
   直道 ⇄ 普通弯道按 |err| 迟滞分级，直角弯不做特殊处理；
   圆环按常见多阶段方案：首个单侧口信号仅记录切点/首口（不改速度、不转向），
   行驶过入环臂距离后再遇第二个单侧口才判实际入环；入环按 element_side 锁存方向，
   入环前段强加权、环内同向加权、出环反向加权（对 CH1/CH2 归一化电感值加权）；
   出环可由出环口信号或累计转角+误差回落触发，反向加权持续一段里程后回直道 */
#define CTRL_STEER_TICK_S 0.01f /* 转向/元素环周期 10 ms，用于转角积分 */

/* ---- 陀螺轴 ---- */
#define CTRL_GYRO_Z_AXIS 2U /* 陀螺输出数组下标（z 轴，装车标定） */

/* 外部目标硬限幅（遥控/定距跟随）：±1.80 m/s（1800 mm/s） */
#define CTRL_EXTERNAL_MAX_MPS 1.80f

/* 仅 TIM6 控制中断在运行态读写；菜单/停车态中断跳过本模块并输出 PWM 0 */
static CtrlDebug s_ctrl_debug; /* 主循环经 ctrl_get_debug 临界区拷贝 */
static pid_inc_t s_speed_pid[CTRL_WHEEL_COUNT];
static pid_dual_t s_steer_pid;

/* 单侧目标状态（m/s，float 不舍入）：循迹/遥控/定距跟随共用一组，按物理加速度步进靠近目标；
   循迹时 goal 为基础速度，外部模式时 goal 为左右侧目标速度 */
typedef struct
{
    float now_mps;
    float goal_mps;
} CtrlSpeedAxis;

static CtrlSpeedAxis s_axis_left;
static CtrlSpeedAxis s_axis_right;
static float s_steer_diff_mps; /* 转向差速 Δv（m/s），仅循迹由双PD 写入，其他模式保持 0 */
static bool s_launching;       /* 起步阶段：到速前用起步档，进入运行模式时置位 */

/* 圆环阶段（常见多阶段方案）：首口仅记录切点，第二口入环，环内/出环加权 */
typedef enum
{
    ROUND_IDLE = 0,     /* 未记录口信号 */
    ROUND_WAIT_ENTRY,   /* 已记录首口/切点，等待第二口 */
    ROUND_ENTERING,     /* 已入环，入环强加权阶段 */
    ROUND_INSIDE,       /* 环内加权阶段 */
    ROUND_EXITING       /* 出环反向加权阶段 */
} RoundaboutStage;

static volatile TrackElement s_element; /* 当前元素（主循环可读） */
static uint16_t s_curve_confirm_cnt;    /* 直道/普通弯道 err 阈值及环内角度出环连续确认计数 */
static uint16_t s_elem_confirm_cnt;     /* 单侧口信号上升/消失连续确认计数 */
static float s_element_angle_deg;       /* 圆环段陀螺 z 轴累计转角（deg，有符号） */
static int8_t s_element_turn_dir;       /* 圆环转向方向：+1 左转、-1 右转、0 未知（入环时按 element_side 锁存） */
static RoundaboutStage s_round_stage;
static float s_trip_m;                  /* 累计行驶里程（m，10 ms 由四轮平均速度积分） */
static float s_round_mark_dist_m;       /* 首口记录时的里程 */
static float s_round_entry_dist_m;      /* 入环时的里程 */
static float s_round_exit_dist_m;       /* 出环触发时的里程 */
static bool s_mouth_active;             /* 当前单侧口信号是否已确认激活（边沿检测用） */
static uint16_t s_em_invalid_cnt; /* 电磁连续无效拍数 */
static bool s_fail_safe; /* 电磁持续失效降速（基础目标 0） */

/* 按物理加速度步进单侧目标：支持正负目标（倒退/过零换向）——
   沿当前运动方向加速用起步/运行加速档，减速、过零换向用减速档，到位钳住不超调 */
static void ctrl_step_base(CtrlSpeedAxis *axis, bool launching)
{
    float diff = axis->goal_mps - axis->now_mps;
    float step;

    if (diff == 0.0f) return;

    if ((axis->now_mps == 0.0f) || ((axis->now_mps > 0.0f) == (diff > 0.0f)))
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
        axis->now_mps += step;
        if (axis->now_mps > axis->goal_mps) axis->now_mps = axis->goal_mps;
    }
    else
    {
        axis->now_mps -= step;
        if (axis->now_mps < axis->goal_mps) axis->now_mps = axis->goal_mps;
    }
}

/* 写左右目标（仅控制中断上下文或 APP_MODE_IDLE 的非运行态调用；循迹模式内部用） */
static void ctrl_set_base_goal(float left_mps, float right_mps)
{
    s_axis_left.goal_mps = left_mps;
    s_axis_right.goal_mps = right_mps;
}

/* 按元素/失效标志设基础目标：直道巡航、弯道/圆环用弯道速度，失效降速为 0 */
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
    s_axis_left.now_mps = 0.0f;
    s_axis_left.goal_mps = 0.0f;
    s_axis_right.now_mps = 0.0f;
    s_axis_right.goal_mps = 0.0f;
    s_launching = true; /* 本次运行从 0 起步：到速前用起步档 */
    s_steer_diff_mps = 0.0f;
    s_curve_confirm_cnt = 0U;
    s_elem_confirm_cnt = 0U;
    s_element_angle_deg = 0.0f;
    s_element_turn_dir = 0;
    s_round_stage = ROUND_IDLE;
    s_trip_m = 0.0f;
    s_round_mark_dist_m = 0.0f;
    s_round_entry_dist_m = 0.0f;
    s_round_exit_dist_m = 0.0f;
    s_mouth_active = false;
    s_em_invalid_cnt = 0U;
    s_fail_safe = false;
    s_ctrl_debug.steer_output_mps = 0.0f;
    s_ctrl_debug.element_angle_deg = 0.0f;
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
    s_ctrl_debug.left_speed_mps = left_sum / (float)left_count;
    s_ctrl_debug.right_speed_mps = right_sum / (float)right_count;
}

/* 按左右侧目标速度驱动四轮增量式 PID 并更新诊断快照（循迹/外部目标共用） */
static void ctrl_drive_wheels(float left_target_mps, float right_target_mps)
{
    uint8_t i;

    for (i = 0U; i < CTRL_WHEEL_COUNT; i++)
    {
        float target_mps;
        float feedback_mps = encoder_get_speed_mps((EncoderId)i);
        float out_duty;
        int32_t pwm;

        if (s_wheel_side[i] == CTRL_SIDE_LEFT)
        {
            target_mps = left_target_mps;
        }
        else
        {
            target_mps = right_target_mps;
        }
        /* 速度 PID 输出为占空比比例（±speed_out_limit），乘 PWM 周期取整为 CCR 比较值 */
        out_duty = pid_inc_calc(&s_speed_pid[i], target_mps, feedback_mps);
        pwm = (int32_t)(out_duty * (float)MOTOR_PWM_PERIOD);
        motor_set_pwm((MotorId)i, pwm);
    }

    s_ctrl_debug.left_target_mps = left_target_mps;
    s_ctrl_debug.right_target_mps = right_target_mps;
    ctrl_update_measured_speed_debug();
}

/* 按对称限幅限制速度（m/s） */
static float ctrl_clamp_mps(float value, float limit)
{
    if (value > limit) return limit;
    if (value < -limit) return -limit;
    return value;
}

/* 累计陀螺转角（10 ms 拍，仅圆环状态调用）；限幅防止丢线空转或积分漂移 */
static void ctrl_element_accumulate_angle(float gyro_z_dps)
{
    s_element_angle_deg += gyro_z_dps * CTRL_STEER_TICK_S;
    if (s_element_angle_deg > g_app_params.element_angle_limit_deg)
    {
        s_element_angle_deg = g_app_params.element_angle_limit_deg;
    }
    else if (s_element_angle_deg < -g_app_params.element_angle_limit_deg)
    {
        s_element_angle_deg = -g_app_params.element_angle_limit_deg;
    }
}

/* 单侧口信号判据：前后向对占比够大且左右不平衡（单侧导线）；
   十字两侧导线都有信号（CH0≈CH3，不平衡度低）不触发 */
static bool ctrl_element_triggered(float element_ratio, float element_imbalance)
{
    if (element_ratio < g_app_params.element_enter_ratio) return false;
    return element_imbalance >= g_app_params.element_imbalance_min;
}

/* 10 ms 累计行驶里程（m）：四轮平均速度 × 控制周期 */
static void ctrl_trip_update(void)
{
    float speed = (encoder_get_speed_mps(ENCODER_FL) + encoder_get_speed_mps(ENCODER_FR) +
                   encoder_get_speed_mps(ENCODER_BL) + encoder_get_speed_mps(ENCODER_BR)) * 0.25f;

    s_trip_m += speed * CTRL_STEER_TICK_S;
}

/* 单侧口信号边沿检测：信号连续确认后产生一次事件；信号消失连续确认后才允许识别下一个口 */
static bool ctrl_mouth_event(float element_ratio, float element_imbalance)
{
    bool strong = ctrl_element_triggered(element_ratio, element_imbalance);

    if (!s_mouth_active)
    {
        if (strong)
        {
            s_elem_confirm_cnt++;
            if (s_elem_confirm_cnt >= g_app_params.element_confirm_ticks)
            {
                s_elem_confirm_cnt = 0U;
                s_mouth_active = true;
                return true;
            }
        }
        else
        {
            s_elem_confirm_cnt = 0U;
        }
    }
    else if (!strong)
    {
        s_elem_confirm_cnt++;
        if (s_elem_confirm_cnt >= g_app_params.element_confirm_ticks)
        {
            s_elem_confirm_cnt = 0U;
            s_mouth_active = false;
        }
    }
    else
    {
        s_elem_confirm_cnt = 0U;
    }
    return false;
}

/* 元素/圆环状态机（10 ms 拍，方案 C 线圈）：
   - 直道 ⇄ 普通弯道按 |err| 迟滞；直角弯不做特殊处理；
   - 首口/切点：第一个单侧口信号只记录里程，不改变速度与转向；
   - 入环：首口后行驶 roundabout_entry_arm_dist_m 以上、且未超过 timeout 距离内出现第二个
     单侧口信号才判实际入环，进入 TRACK_ROUNDABOUT 并锁存方向；
   - 环内：入环强加权持续到累计转角 roundabout_entry_angle_deg，之后环内加权；
   - 出环：入环后行驶超过 exit_arm_dist 才接受出环口信号；无口信号时累计转角达到
     roundabout_exit_deg 且 |err| 回落连续确认也触发；反向加权持续 exit_hold_dist 后回直道 */
static void ctrl_update_element(float err, float element_ratio, float element_side,
                                float element_imbalance, float gyro_z_dps)
{
    float abs_err = pid_abs(err);
    bool mouth_event = ctrl_mouth_event(element_ratio, element_imbalance);
    float dist_since_mark = s_trip_m - s_round_mark_dist_m;

    switch (s_round_stage)
    {
        case ROUND_IDLE:
            if (mouth_event)
            {
                s_round_mark_dist_m = s_trip_m;
                s_round_stage = ROUND_WAIT_ENTRY;
            }
            break;

        case ROUND_WAIT_ENTRY:
            if (dist_since_mark > g_app_params.roundabout_entry_timeout_dist_m)
            {
                s_round_stage = ROUND_IDLE;
            }
            else if (mouth_event && (dist_since_mark >= g_app_params.roundabout_entry_arm_dist_m))
            {
                s_round_stage = ROUND_ENTERING;
                s_element = TRACK_ROUNDABOUT;
                s_element_angle_deg = 0.0f;
                if (element_side > 0.0f) s_element_turn_dir = 1;
                else if (element_side < 0.0f) s_element_turn_dir = -1;
                else s_element_turn_dir = 0;
                s_round_entry_dist_m = s_trip_m;
                s_curve_confirm_cnt = 0U;
                ctrl_apply_element_speed();
            }
            break;

        case ROUND_ENTERING:
            ctrl_element_accumulate_angle(gyro_z_dps);
            if (pid_abs(s_element_angle_deg) >= g_app_params.roundabout_entry_angle_deg)
            {
                s_round_stage = ROUND_INSIDE;
            }
            break;

        case ROUND_INSIDE:
            ctrl_element_accumulate_angle(gyro_z_dps);
            if ((s_trip_m - s_round_entry_dist_m) >= g_app_params.roundabout_exit_arm_dist_m)
            {
                if (mouth_event)
                {
                    s_round_stage = ROUND_EXITING;
                    s_round_exit_dist_m = s_trip_m;
                    s_curve_confirm_cnt = 0U;
                }
                else if ((pid_abs(s_element_angle_deg) >= g_app_params.roundabout_exit_deg) &&
                         (abs_err <= g_app_params.curve_err_exit))
                {
                    s_curve_confirm_cnt++;
                    if (s_curve_confirm_cnt >= g_app_params.element_confirm_ticks)
                    {
                        s_round_stage = ROUND_EXITING;
                        s_round_exit_dist_m = s_trip_m;
                        s_curve_confirm_cnt = 0U;
                    }
                }
                else
                {
                    s_curve_confirm_cnt = 0U;
                }
            }
            else
            {
                s_curve_confirm_cnt = 0U;
            }
            break;

        case ROUND_EXITING:
            ctrl_element_accumulate_angle(gyro_z_dps);
            if ((s_trip_m - s_round_exit_dist_m) >= g_app_params.roundabout_exit_hold_dist_m)
            {
                s_round_stage = ROUND_IDLE;
                s_element = TRACK_STRAIGHT;
                s_element_angle_deg = 0.0f;
                s_element_turn_dir = 0;
                s_curve_confirm_cnt = 0U;
                ctrl_apply_element_speed();
            }
            break;

        default:
            s_round_stage = ROUND_IDLE;
            break;
    }

    /* 非圆环状态只做直道/普通弯道迟滞（不对直角弯做特殊处理） */
    if (s_element != TRACK_ROUNDABOUT)
    {
        if (s_element == TRACK_STRAIGHT)
        {
            if (abs_err >= g_app_params.curve_err_enter)
            {
                s_curve_confirm_cnt++;
                if (s_curve_confirm_cnt >= g_app_params.element_confirm_ticks)
                {
                    s_element = TRACK_CURVE;
                    s_curve_confirm_cnt = 0U;
                    ctrl_apply_element_speed();
                }
            }
            else
            {
                s_curve_confirm_cnt = 0U;
            }
        }
        else if (s_element == TRACK_CURVE)
        {
            if (abs_err <= g_app_params.curve_err_exit)
            {
                s_curve_confirm_cnt++;
                if (s_curve_confirm_cnt >= g_app_params.element_confirm_ticks)
                {
                    s_element = TRACK_STRAIGHT;
                    s_curve_confirm_cnt = 0U;
                    ctrl_apply_element_speed();
                }
            }
            else
            {
                s_curve_confirm_cnt = 0U;
            }
        }
        else
        {
            s_element = TRACK_STRAIGHT;
            ctrl_apply_element_speed();
        }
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
    ctrl_reset_runtime();      /* 清步进/差速/保护计数，左右目标从 0 起步（launching=true） */
    ctrl_apply_element_speed(); /* 循迹基础目标：按元素与 g_app_params 当前值；
                                   非循迹模式由 app_enter_mode 随后清零目标 */
    s_ctrl_debug.track_element = (float)s_element;
}

/* 5 ms 统一速度拍（循迹/遥控/定距跟随共用）：左右目标斜坡步进 → 叠加转向差速 → 四轮 PID */
void ctrl_speed_update(void)
{
    bool launching = s_launching;
    float left_target_mps;
    float right_target_mps;

    ctrl_step_base(&s_axis_left, launching);
    ctrl_step_base(&s_axis_right, launching);

    /* 起步阶段结束条件：存在非零目标且两侧都已到达目标（到速后改用运行加速档；支持负目标） */
    if (s_launching &&
        ((s_axis_left.goal_mps != 0.0f) || (s_axis_right.goal_mps != 0.0f)) &&
        (s_axis_left.now_mps == s_axis_left.goal_mps) &&
        (s_axis_right.now_mps == s_axis_right.goal_mps))
    {
        s_launching = false;
    }

    /* 左右轮目标 = 斜坡后左右目标 ± 转向差速（m/s，float 不舍入）；
       差速仅循迹非零且即时叠加不经过斜坡，外部模式 s_steer_diff_mps 保持 0 */
    left_target_mps = s_axis_left.now_mps - s_steer_diff_mps;
    right_target_mps = s_axis_right.now_mps + s_steer_diff_mps;

    ctrl_drive_wheels(left_target_mps, right_target_mps);
}

void ctrl_set_external_target(float left_mps, float right_mps)
{
    uint32_t primask;

    left_mps = ctrl_clamp_mps(left_mps, CTRL_EXTERNAL_MAX_MPS);
    right_mps = ctrl_clamp_mps(right_mps, CTRL_EXTERNAL_MAX_MPS);

    /* 与 TIM6 中断的 ctrl_speed_update 共享目标，短临界区保证成对更新 */
    primask = __get_PRIMASK();
    __disable_irq();
    s_axis_left.goal_mps = left_mps;
    s_axis_right.goal_mps = right_mps;
    __set_PRIMASK(primask);
}

/* 写转向环诊断快照字段（同一控制拍尾部调用） */
static void ctrl_update_steer_debug(float err, float gyro_z_dps, float steer_mps)
{
    s_ctrl_debug.track_error = err;
    s_ctrl_debug.gyro_z_dps = gyro_z_dps;
    s_ctrl_debug.steer_output_mps = steer_mps;
    s_ctrl_debug.track_element = (float)s_element;
    s_ctrl_debug.element_angle_deg = s_element_angle_deg;
}

void ctrl_steer_update(void)
{
    float gyro_z_dps = 0.0f;
    float err;
    float steer_calc_mps;
    EmTrackFeatures em;
    float acc_g[3];
    float gyro_dps[3];

    ctrl_trip_update(); /* 10 ms 累计里程，供圆环口距/入出环距离判定 */

    /* 双PD 增益/限幅/死区已在 ctrl_init() 从 g_app_params 载入，运行期不变；输出为 m/s */
    /* IMU 未就绪或读失败按 0 角速度继续（双PD 退化为误差 PD），不阻塞转向环 */
    if (imu963ra_read(acc_g, gyro_dps))
    {
        gyro_z_dps = gyro_dps[CTRL_GYRO_Z_AXIS];
    }

    /* 同一拍快照取横偏、元素对占比与有效性：采样链路不完整或幅值判据无效都按失效处理 */
    if (!em_track_get_features(&em) || !em.signal_valid)
    {
        /* 横偏不可信：差速清零并复位双PD（避免恢复瞬间微分冲击），不把 0 当正常居中 */
        s_steer_diff_mps = 0.0f;
        pid_dual_reset(&s_steer_pid);
        if (s_em_invalid_cnt < g_app_params.em_invalid_stop_ticks)
        {
            s_em_invalid_cnt++;
            if (s_em_invalid_cnt >= g_app_params.em_invalid_stop_ticks)
            {
                s_fail_safe = true;
                ctrl_apply_element_speed();
            }
        }
        ctrl_update_steer_debug(0.0f, gyro_z_dps, 0.0f);
        return;
    }

    /* 采样恢复：清失效计数；若曾进入失效降速则恢复当前元素速度（步长限速回升） */
    s_em_invalid_cnt = 0U;
    if (s_fail_safe)
    {
        s_fail_safe = false;
        ctrl_apply_element_speed();
    }

    err = em.error;
    ctrl_update_element(err, em.element_ratio, em.element_side, em.element_imbalance, gyro_z_dps);

    /* 左右向对 err 不反号（中间对 ±22 mm 单调区约 ±7.8 cm）：直角弯与普通段直接送双PD；
       圆环按电感值加权（参考开源电磁方案）：入环阶段强加权、环内同向加权、出环阶段反侧加权，
       对转向侧 CH1/CH2 归一化值乘权重后再算 err */
    if ((s_element == TRACK_ROUNDABOUT) && (s_element_turn_dir != 0))
    {
        float left = em.norm[EM_CH_TRACK_LEFT];
        float right = em.norm[EM_CH_TRACK_RIGHT];
        float weight;
        int8_t weighted_dir = s_element_turn_dir;

        if (s_round_stage == ROUND_EXITING)
        {
            weighted_dir = (int8_t)(-s_element_turn_dir);
            weight = g_app_params.element_exit_weight;
        }
        else if (s_round_stage == ROUND_ENTERING)
        {
            weight = g_app_params.element_entry_weight;
        }
        else
        {
            weight = g_app_params.element_ring_weight;
        }
        if (weighted_dir > 0)
        {
            left *= weight;
        }
        else
        {
            right *= weight;
        }
        if ((left + right) > 0.0f)
        {
            err = (left - right) / (left + right);
        }
    }
    steer_calc_mps = pid_dual_calc(&s_steer_pid, err, gyro_z_dps);

    /* 差速直接使用 m/s 浮点值，不舍入：左右轮目标 = 斜坡后左右目标 ± 差速 Δv */
    s_steer_diff_mps = steer_calc_mps;
    ctrl_update_steer_debug(err, gyro_z_dps, s_steer_diff_mps);
}

void ctrl_get_debug(CtrlDebug *out)
{
    uint32_t primask;

    primask = __get_PRIMASK();
    __disable_irq();
    *out = s_ctrl_debug;
    __set_PRIMASK(primask);
}
