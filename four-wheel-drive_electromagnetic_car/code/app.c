/**
  * @file    app.c
  * @brief   应用层：运行模式状态机（菜单/循迹/遥控/定距跟随）、初始化序列、主循环时间片、
  *          无线协议收发（ACK payload 遥测）、ToF 缓存与演示模式运行页刷新
  * @author  sdadz-luo
  */

#include "headline.h"

#define APP_SYS_CLK_HZ       480000000U /* 系统时钟自检目标（HSE 25 MHz → PLL1） */
#define APP_INPUT_PERIOD_MS  10U        /* 按键/无线/ToF 轮询节拍（100 Hz） */
#define APP_DEBUG_PERIOD_MS  10U        /* 串口命令解析与 VOFA 发送周期（100 Hz） */
#define APP_SCREEN_PERIOD_MS 100U       /* 演示模式运行页刷新周期（10 Hz） */

/* 循迹发车延时：留反应时间；期间 APP_MODE_IDLE，采样继续、PWM 0 */
#define APP_START_DELAY_MS   1000U

/* 遥控模式：连续 300 ms 无有效控制帧 → 零目标减速停车（失联保护） */
#define APP_REMOTE_TIMEOUT_MS 300U

/* 超过 200 ms 无新 ToF 数据 → 测距缓存判无效（定距跟随零目标） */
#define APP_TOF_TIMEOUT_MS 200U

/* 外设初始化失败重试间隔（NRF24 主循环/菜单；ToF 定距跟随模式） */
#define APP_RETRY_PERIOD_MS 1000U

/* VOFA 通道 0–7 依次对应 CtrlDebug 的 8 个字段（0–3/6 为速度/差速 m/s），PC 端按此顺序绑定 */
#define APP_VOFA_CH_COUNT 8U

/* 串口命令行解析缓冲：单次读取块与行缓冲大小（含 '\0'） */
#define APP_CMD_RX_CHUNK  16U
#define APP_CMD_LINE_SIZE 16U

/* 单拍最多处理的 RX FIFO 帧数（NRF24 RX FIFO 深度 3，多取一帧兜底） */
#define APP_RADIO_BATCH 4U

/* 当前模式：TIM6 中断据此分派控制环（主循环写，中断只读） */
volatile AppMode g_app_mode = APP_MODE_IDLE;

/* 无线接收入站命令（主循环解析上行帧后返回） */
typedef enum
{
    APP_CMD_NONE = 0,
    APP_CMD_ENTER_REMOTE,
    APP_CMD_ENTER_HOLD,
    APP_CMD_EXIT_MENU
} AppModeCommand;

/* 遥控状态（主循环读写；s_hold_estop 由 TIM6 10 ms 位置环拍读取） */
static ProtoControl s_remote_ctrl;      /* 最近一帧合法上行控制帧（仅 REMOTE 使用） */
static bool s_remote_frame_seen;        /* 进入 REMOTE 后是否收到过合法帧 */
static uint32_t s_last_remote_frame_ms; /* 最近合法帧到达时刻（REMOTE 安全门） */
static bool s_remote_forced_zero;       /* REMOTE 当前输出是否被安全门强制 0 */
static volatile bool s_hold_estop;      /* 定距跟随急停锁存（收到 ESTOP=0 合法帧解除） */
static uint8_t s_telemetry_seq;         /* 下行遥测帧序号 */

/* ToF 测距缓存：主循环临界区写，TIM6 中断（定距跟随位置环）与主循环读 */
static volatile bool s_tof_valid;
static volatile int16_t s_tof_distance_mm;
static volatile uint8_t s_tof_target_count;
static uint32_t s_tof_update_ms;        /* 最近一次 tof_read 成功时刻（仅主循环） */

/* 时间片与重试计时 */
static uint32_t s_last_input_ms;
static uint32_t s_last_debug_ms;
static uint32_t s_last_screen_ms;
static uint32_t s_last_nrf_retry_ms;
static uint32_t s_last_tof_retry_ms;

/* 串口文本行解析状态（主循环 100 Hz 调用；app_serial_reset 丢弃停机期间残留） */
static char s_cmd_line[APP_CMD_LINE_SIZE]; /* 当前行缓冲（含 '\0'） */
static uint8_t s_cmd_len = 0U;             /* 已收字节数 */
static bool s_cmd_overflow = false;        /* 超长行丢弃到下一个换行 */

/* 有界格式化：错误或截断（超出 size）时把 buf 置空串，避免显示半截内容 */
static void app_format(char *buf, size_t size, const char *fmt, ...)
{
    va_list args;
    int n;

    if ((buf == NULL) || (size == 0U)) return;

    va_start(args, fmt);
    n = vsnprintf(buf, size, fmt, args);
    va_end(args);
    if ((n < 0) || ((size_t)n >= size))
    {
        buf[0] = '\0';
    }
}

/* 速度 m/s → 带符号两位小数文本（屏幕运行页显示用，四舍五入） */
static void app_format_speed(char *dst, size_t size, float value)
{
    float scaled = value * 100.0f;
    int32_t rounded;
    uint32_t magnitude;
    const char *sign = "";

    if (scaled >= 0.0f)
    {
        rounded = (int32_t)(scaled + 0.5f);
    }
    else
    {
        rounded = (int32_t)(scaled - 0.5f);
    }
    if (rounded < 0)
    {
        magnitude = (uint32_t)(-rounded);
        sign = "-";
    }
    else
    {
        magnitude = (uint32_t)rounded;
    }
    app_format(dst, size, "%s%lu.%02lu", sign,
               (unsigned long)(magnitude / 100U), (unsigned long)(magnitude % 100U));
}

/* 速度 m/s → mm/s（四舍五入并限幅 int16，遥测帧用） */
static int16_t app_speed_to_mm_s(float speed_mps)
{
    float scaled = speed_mps * 1000.0f;

    if (scaled >= 32767.0f) scaled = 32767.0f;
    if (scaled <= -32768.0f) scaled = -32768.0f;
    if (scaled >= 0.0f)
    {
        scaled += 0.5f;
    }
    else
    {
        scaled -= 0.5f;
    }
    return (int16_t)scaled;
}

/* 对称限幅 */
static float app_clamp_speed(float value, float limit)
{
    if (value > limit) return limit;
    if (value < -limit) return -limit;
    return value;
}

/* 组装 8 通道诊断快照并发送一帧 JustFloat（主循环 100 Hz） */
static void app_vofa_send(void)
{
    CtrlDebug dbg;
    float channels[APP_VOFA_CH_COUNT];

    ctrl_get_debug(&dbg);
    channels[0] = dbg.left_target_mps;
    channels[1] = dbg.left_speed_mps;
    channels[2] = dbg.right_target_mps;
    channels[3] = dbg.right_speed_mps;
    channels[4] = dbg.track_error;
    channels[5] = dbg.gyro_z_dps;
    channels[6] = dbg.steer_output_mps;
    channels[7] = dbg.track_element;

    vofa_send(channels, (uint8_t)APP_VOFA_CH_COUNT);
}

/* 串口文本行解析（主循环调用）：仅识别 "stop"，不回显文本；返回是否收到停车命令 */
static bool app_cmd_poll(void)
{
    bool stop_requested = false;
    uint8_t rx[APP_CMD_RX_CHUNK];
    uint16_t n;
    uint16_t i;

    n = uart_read_bytes(rx, (uint16_t)sizeof(rx));
    for (i = 0U; i < n; i++)
    {
        char c = (char)rx[i];

        if (c == '\r') continue;

        if (c == '\n')
        {
            s_cmd_line[s_cmd_len] = '\0';
            if (!s_cmd_overflow && (strcmp(s_cmd_line, "stop") == 0)) stop_requested = true;
            s_cmd_len = 0U;
            s_cmd_overflow = false;
            continue;
        }

        if (s_cmd_len < (APP_CMD_LINE_SIZE - 1U))
        {
            s_cmd_line[s_cmd_len] = c;
            s_cmd_len++;
        }
        else
        {
            s_cmd_overflow = true; /* 超长行丢弃到换行后重新同步 */
        }
    }
    return stop_requested;
}

/* 丢弃停机/菜单期间到达的串口字节与未完成行，避免恢复运行后误触发旧 stop */
static void app_serial_reset(void)
{
    uart_rx_flush();
    s_cmd_len = 0U;
    s_cmd_overflow = false;
}

/* 组一帧下行遥测并装载为 ACK payload（主循环调用；无线未就绪时直接返回） */
static void app_telemetry_load(void)
{
    ProtoTelemetry telemetry;
    CtrlDebug dbg;
    uint8_t frame[PROTO_FRAME_SIZE];
    uint8_t status = 0U;
    bool stopped;

    if (!nrf24_is_ready()) return;

    memset(&telemetry, 0, sizeof(telemetry));
    ctrl_get_debug(&dbg);

    telemetry.left_speed_mm_s = app_speed_to_mm_s(dbg.left_speed_mps);
    telemetry.right_speed_mm_s = app_speed_to_mm_s(dbg.right_speed_mps);
    telemetry.speed_mm_s = app_speed_to_mm_s((dbg.left_speed_mps + dbg.right_speed_mps) * 0.5f);

    if (s_tof_valid)
    {
        status |= PROTO_STATUS_TOF_VALID;
        telemetry.tof_distance_mm = (uint16_t)s_tof_distance_mm;
        telemetry.tof_target_count = s_tof_target_count;
    }
    else
    {
        telemetry.tof_distance_mm = PROTO_TOF_INVALID_MM;
    }
    if (tof_is_ready()) status |= PROTO_STATUS_TOF_READY;

    if (g_app_mode == APP_MODE_REMOTE)
    {
        status |= PROTO_STATUS_REMOTE_ACTIVE;
        stopped = s_remote_forced_zero;
    }
    else if (g_app_mode == APP_MODE_HOLD)
    {
        stopped = (s_hold_estop || (!s_tof_valid));
    }
    else if (g_app_mode == APP_MODE_IDLE)
    {
        stopped = true;
    }
    else
    {
        stopped = false; /* 循迹由控制层自行决定速度 */
    }
    if (stopped) status |= PROTO_STATUS_STOPPED;

    telemetry.status = status;
    telemetry.mode = (uint8_t)g_app_mode;

    proto_encode_telemetry(frame, s_telemetry_seq, &telemetry);
    s_telemetry_seq++;
    (void)nrf24_load_ack_payload(frame);
}

/* 轮询 ToF 新一帧并更新测距缓存；超时无新数据判无效（主循环调用） */
static void app_tof_poll(uint32_t now)
{
    TofResult result;
    uint32_t primask;

    if (tof_read(&result))
    {
        primask = __get_PRIMASK();
        __disable_irq();
        s_tof_valid = result.valid;
        s_tof_distance_mm = result.distance_mm;
        s_tof_target_count = result.target_count;
        __set_PRIMASK(primask);
        s_tof_update_ms = now;
    }
    if (s_tof_valid && ((uint32_t)(now - s_tof_update_ms) > APP_TOF_TIMEOUT_MS))
    {
        primask = __get_PRIMASK();
        __disable_irq();
        s_tof_valid = false;
        __set_PRIMASK(primask);
    }
}

/* ToF 未就绪时每 1 s 重试初始化（定距跟随模式主循环调用） */
static void app_tof_retry(uint32_t now)
{
    if (!tof_is_ready() && ((uint32_t)(now - s_last_tof_retry_ms) >= APP_RETRY_PERIOD_MS))
    {
        s_last_tof_retry_ms = now;
        (void)tof_init();
    }
}

/* 遥控模式安全门：仅在有效帧（300 ms 内）、ARM=1、ESTOP=0 时输出目标，
   否则左右目标强制 0（斜坡减速）；目标按 speed_limit 与硬限幅 ±1.8 m/s 限幅 */
static void app_remote_update_target(uint32_t now)
{
    bool fresh;
    float limit_mps;
    float left_mps;
    float right_mps;

    fresh = s_remote_frame_seen &&
            ((uint32_t)(now - s_last_remote_frame_ms) <= APP_REMOTE_TIMEOUT_MS);
    if (!fresh ||
        ((s_remote_ctrl.flags & PROTO_FLAG_ARM) == 0U) ||
        ((s_remote_ctrl.flags & PROTO_FLAG_ESTOP) != 0U))
    {
        s_remote_forced_zero = true;
        ctrl_set_external_target(0.0f, 0.0f);
        return;
    }

    s_remote_forced_zero = false;
    limit_mps = (float)s_remote_ctrl.speed_limit_mm_s / 1000.0f;
    left_mps = app_clamp_speed((float)s_remote_ctrl.left_target_mm_s / 1000.0f, limit_mps);
    right_mps = app_clamp_speed((float)s_remote_ctrl.right_target_mm_s / 1000.0f, limit_mps);
    ctrl_set_external_target(left_mps, right_mps);
}

/* 模式切换请求解码（幂等：请求目标与当前模式相同时不动作） */
static AppModeCommand app_mode_request_command(uint8_t mode_req)
{
    if (mode_req == PROTO_MODE_REQ_REMOTE)
    {
        if (g_app_mode != APP_MODE_REMOTE) return APP_CMD_ENTER_REMOTE;
    }
    else if (mode_req == PROTO_MODE_REQ_HOLD)
    {
        if (g_app_mode != APP_MODE_HOLD) return APP_CMD_ENTER_HOLD;
    }
    else if (mode_req == PROTO_MODE_REQ_EXIT)
    {
        if (g_app_mode != APP_MODE_IDLE) return APP_CMD_EXIT_MENU;
    }
    return APP_CMD_NONE;
}

/* 轮询无线接收：解析上行控制帧并按当前模式处理，随后组装下一帧 ACK 遥测；
   返回入站模式切换命令（循迹模式忽略全部遥控器命令，仅回报遥测） */
static AppModeCommand app_radio_poll(uint32_t now)
{
    AppModeCommand cmd = APP_CMD_NONE;
    uint8_t frame[PROTO_FRAME_SIZE];
    uint8_t i;

    for (i = 0U; i < APP_RADIO_BATCH; i++)
    {
        ProtoControl control;
        AppModeCommand next_cmd;

        if (!nrf24_data_ready()) break;
        if (!nrf24_read_payload(frame)) break;
        if (!proto_parse_control(frame, &control)) continue; /* 非法帧丢弃 */

        if (g_app_mode == APP_MODE_TRACK)
        {
            /* 循迹模式不接受遥控器命令（模式请求/ARM/ESTOP/摇杆目标全部忽略），只回报遥测 */
        }
        else if (g_app_mode == APP_MODE_REMOTE)
        {
            s_remote_ctrl = control;
            s_remote_frame_seen = true;
            s_last_remote_frame_ms = now;
            next_cmd = app_mode_request_command(control.mode_req);
            if (next_cmd != APP_CMD_NONE) cmd = next_cmd;
            app_remote_update_target(now);
        }
        else if (g_app_mode == APP_MODE_HOLD)
        {
            s_hold_estop = ((control.flags & PROTO_FLAG_ESTOP) != 0U);
            next_cmd = app_mode_request_command(control.mode_req);
            if (next_cmd != APP_CMD_NONE) cmd = next_cmd;
        }
        else
        {
            next_cmd = app_mode_request_command(control.mode_req);
            if (next_cmd != APP_CMD_NONE) cmd = next_cmd;
        }

        app_telemetry_load();
    }
    return cmd;
}

/* NRF24 未就绪时每 1 s 重试初始化（主循环/菜单调用） */
static void app_radio_retry(uint32_t now)
{
    if (!nrf24_is_ready() && ((uint32_t)(now - s_last_nrf_retry_ms) >= APP_RETRY_PERIOD_MS))
    {
        s_last_nrf_retry_ms = now;
        if (nrf24_init())
        {
            app_telemetry_load();
        }
    }
}

/* 演示模式运行页 10 Hz 刷新（仅遥控/定距跟随；循迹模式屏幕已关闭） */
static void app_screen_refresh(void)
{
    char lines[SCREEN_RUN_LINE_COUNT][SCREEN_RUN_LINE_SIZE];
    char left_str[16];
    char right_str[16];
    char speed_str[16];
    CtrlDebug dbg;
    uint32_t now = HAL_GetTick();
    uint8_t i;

    for (i = 0U; i < SCREEN_RUN_LINE_COUNT; i++) lines[i][0] = '\0';
    ctrl_get_debug(&dbg);

    if (g_app_mode == APP_MODE_REMOTE)
    {
        const char *state;
        bool fresh = s_remote_frame_seen &&
                     ((uint32_t)(now - s_last_remote_frame_ms) <= APP_REMOTE_TIMEOUT_MS);

        if (!s_remote_frame_seen)
        {
            state = "等待遥控帧";
        }
        else if (!fresh)
        {
            state = "遥控失联";
        }
        else if ((s_remote_ctrl.flags & PROTO_FLAG_ESTOP) != 0U)
        {
            state = "急停";
        }
        else if ((s_remote_ctrl.flags & PROTO_FLAG_ARM) == 0U)
        {
            state = "未使能";
        }
        else
        {
            state = "正常";
        }

        app_format(lines[0], SCREEN_RUN_LINE_SIZE, "遥控模式");
        app_format(lines[1], SCREEN_RUN_LINE_SIZE, "状态:%s", state);
        if (s_remote_frame_seen)
        {
            app_format(lines[2], SCREEN_RUN_LINE_SIZE, "目标 L%d R%d mm/s",
                       (int)s_remote_ctrl.left_target_mm_s, (int)s_remote_ctrl.right_target_mm_s);
        }
        else
        {
            app_format(lines[2], SCREEN_RUN_LINE_SIZE, "目标 --");
        }
        app_format_speed(left_str, sizeof(left_str), dbg.left_speed_mps);
        app_format_speed(right_str, sizeof(right_str), dbg.right_speed_mps);
        app_format(lines[3], SCREEN_RUN_LINE_SIZE, "实际 L%s R%s m/s", left_str, right_str);
        if (s_tof_valid)
        {
            app_format(lines[4], SCREEN_RUN_LINE_SIZE, "ToF %d mm", (int)s_tof_distance_mm);
        }
        else
        {
            app_format(lines[4], SCREEN_RUN_LINE_SIZE, "ToF ---");
        }
    }
    else if (g_app_mode == APP_MODE_HOLD)
    {
        const char *state;
        int target_mm = (int)(g_app_params.hold_target_mm + 0.5f);
        float body_speed = (dbg.left_speed_mps + dbg.right_speed_mps) * 0.5f;

        if (s_hold_estop)
        {
            state = "急停";
        }
        else if (!tof_is_ready())
        {
            state = "ToF未就绪";
        }
        else if (!s_tof_valid)
        {
            state = "无目标";
        }
        else
        {
            state = "跟随中";
        }

        app_format(lines[0], SCREEN_RUN_LINE_SIZE, "定距跟随");
        app_format(lines[1], SCREEN_RUN_LINE_SIZE, "状态:%s", state);
        app_format(lines[2], SCREEN_RUN_LINE_SIZE, "目标:%d mm", target_mm);
        if (s_tof_valid)
        {
            app_format(lines[3], SCREEN_RUN_LINE_SIZE, "距离:%d mm", (int)s_tof_distance_mm);
        }
        else
        {
            app_format(lines[3], SCREEN_RUN_LINE_SIZE, "距离:---");
        }
        app_format_speed(speed_str, sizeof(speed_str), body_speed);
        app_format(lines[4], SCREEN_RUN_LINE_SIZE, "实际:%s m/s 目标数:%u",
                   speed_str, (unsigned int)s_tof_target_count);
    }
    else
    {
        return;
    }

    (void)screen_run_show(lines);
}

/* 进入指定运行模式：先切 IDLE 保证 TIM6 走停车分支零输出，复位控制环与状态后再置模式 */
static void app_enter_mode(AppMode mode)
{
    uint32_t now;

    g_app_mode = APP_MODE_IDLE;
    motor_stop_all();

    if (mode == APP_MODE_TRACK)
    {
        /* 循迹先关背光（失败按屏幕故障处理），再留发车反应时间；期间 PWM 0 */
        if (!screen_mode_enter(mode)) Error_Handler();
        HAL_Delay(APP_START_DELAY_MS);
    }
    if ((mode == APP_MODE_HOLD) && !tof_is_ready())
    {
        (void)tof_init(); /* 进入定距跟随时补一次初始化，失败由主循环每 1 s 重试 */
    }

    ctrl_init();
    app_serial_reset();

    s_remote_frame_seen = false;
    memset(&s_remote_ctrl, 0, sizeof(s_remote_ctrl));
    s_remote_forced_zero = true;
    s_hold_estop = false;

    now = HAL_GetTick();
    s_last_remote_frame_ms = now;
    s_last_input_ms = now;
    s_last_debug_ms = now;
    s_last_screen_ms = now;
    s_last_tof_retry_ms = now;
    s_last_nrf_retry_ms = now;

    g_app_mode = mode;
    if (mode != APP_MODE_TRACK)
    {
        (void)screen_mode_enter(mode); /* 演示模式运行页切换失败不阻塞运行 */
    }
    app_telemetry_load();
}

/* 退出运行态回菜单（串口 stop / 遥控器退出请求）：停车并复位，下次 app_main 进入阻塞菜单 */
static void app_exit_to_menu(void)
{
    g_app_mode = APP_MODE_IDLE;
    motor_stop_all();
    ctrl_init();
    app_serial_reset();
    s_remote_frame_seen = false;
    memset(&s_remote_ctrl, 0, sizeof(s_remote_ctrl));
    s_remote_forced_zero = true;
    s_hold_estop = false;
    app_telemetry_load();
}

/* IDLE 态：阻塞式菜单（内部每拍 app_menu_poll 处理遥控器请求），返回后进入选定模式 */
static void app_idle_session(void)
{
    AppMode choice;

    g_app_mode = APP_MODE_IDLE;
    motor_stop_all();
    choice = screen_menu();
    if (choice == APP_MODE_IDLE) return;
    app_enter_mode(choice);
}

/* 屏幕菜单循环每 ~10 ms 调用：轮询无线/ToF（菜单态不重试 ToF 初始化，避免阻塞菜单） */
AppMode app_menu_poll(void)
{
    uint32_t now = HAL_GetTick();
    AppModeCommand cmd;

    app_radio_retry(now);
    app_tof_poll(now);
    cmd = app_radio_poll(now);
    if (cmd == APP_CMD_ENTER_REMOTE) return APP_MODE_REMOTE;
    if (cmd == APP_CMD_ENTER_HOLD) return APP_MODE_HOLD;
    return APP_MODE_IDLE;
}

/* TIM6 10 ms 中断拍（仅 APP_MODE_HOLD）：读 ToF 缓存与编码器平均速度，写外部目标 */
void app_hold_control_tick(void)
{
    float speed;
    float output_mps;

    if (s_hold_estop)
    {
        ctrl_set_external_target(0.0f, 0.0f);
        return;
    }

    speed = (encoder_get_speed_mps(ENCODER_FL) + encoder_get_speed_mps(ENCODER_FR) +
             encoder_get_speed_mps(ENCODER_BL) + encoder_get_speed_mps(ENCODER_BR)) * 0.25f;
    output_mps = tof_hold_update(s_tof_valid, s_tof_distance_mm, speed);
    ctrl_set_external_target(output_mps, output_mps);
}

/* 初始化序列：CubeMX 的 HAL/时钟/MX_*_Init 已由 main.c 完成，本函数在其后调用 */
void app_init(void)
{
    uint32_t now;

    g_app_mode = APP_MODE_IDLE;
    s_remote_frame_seen = false;
    s_remote_forced_zero = true;
    s_hold_estop = false;
    s_telemetry_seq = 0U;
    s_tof_valid = false;
    s_tof_distance_mm = 0;
    s_tof_target_count = 0U;

    app_params_init(); /* 先加载参数，供各模块初始化使用 */
    uart_init();

    HAL_RCC_GetSysClockFreq();

    /* 屏幕为菜单入口：上电调用驱动显示启动页并进入参数菜单；
       菜单内屏幕发送/创建失败由 screen.c 直接进入 Error_Handler() */
    ips200pro_init();
    screen_init();

    encoder_init();
    em_track_init();
    imu963ra_init(); /* 失败不阻塞启动，控制环按陀螺 0 处理 */
    ctrl_init();

    now = HAL_GetTick();
    s_tof_update_ms = now;
    s_last_remote_frame_ms = now;
    s_last_input_ms = now;
    s_last_debug_ms = now;
    s_last_screen_ms = now;
    s_last_nrf_retry_ms = now;
    s_last_tof_retry_ms = now;

    (void)nrf24_init(); /* 失败不阻塞启动，主循环/菜单每 1 s 重试 */
    (void)tof_init();   /* 失败不阻塞启动，定距跟随模式每 1 s 重试 */

    motor_init();         /* 最后使能执行机构，PWM 初始 0 */
    app_telemetry_load(); /* 预装首帧遥测（无线就绪时） */

    HAL_TIM_Base_Start_IT(&htim6);
}

/* 主循环：IDLE 时阻塞在菜单；运行态按 10 ms 时间片轮询按键状态机、无线与 ToF，
   100 Hz 串口命令/VOFA，演示模式 10 Hz 刷新屏幕运行页 */
void app_main(void)
{
    uint32_t now;

    if (g_app_mode == APP_MODE_IDLE)
    {
        app_idle_session();
        return;
    }

    now = HAL_GetTick();
    if ((uint32_t)(now - s_last_input_ms) >= APP_INPUT_PERIOD_MS)
    {
        AppModeCommand cmd;

        s_last_input_ms = now;
        key_read(); /* 仅维持按键状态机；运行期按键不消费 */
        app_radio_retry(now);
        app_tof_poll(now);
        if (g_app_mode == APP_MODE_HOLD)
        {
            app_tof_retry(now);
        }
        cmd = app_radio_poll(now);
        if (cmd == APP_CMD_ENTER_REMOTE)
        {
            app_enter_mode(APP_MODE_REMOTE);
            return;
        }
        if (cmd == APP_CMD_ENTER_HOLD)
        {
            app_enter_mode(APP_MODE_HOLD);
            return;
        }
        if (cmd == APP_CMD_EXIT_MENU)
        {
            app_exit_to_menu();
            return;
        }
        if (g_app_mode == APP_MODE_REMOTE)
        {
            app_remote_update_target(now); /* 帧超时后持续零目标减速 */
        }
    }

    now = HAL_GetTick();
    if ((uint32_t)(now - s_last_debug_ms) >= APP_DEBUG_PERIOD_MS)
    {
        s_last_debug_ms = now;
        if (app_cmd_poll())
        {
            app_exit_to_menu();
            return;
        }
        app_vofa_send(); /* 运行态（循迹/遥控/定距跟随）发送波形 */
    }

    if ((g_app_mode == APP_MODE_REMOTE) || (g_app_mode == APP_MODE_HOLD))
    {
        now = HAL_GetTick();
        if ((uint32_t)(now - s_last_screen_ms) >= APP_SCREEN_PERIOD_MS)
        {
            s_last_screen_ms = now;
            app_screen_refresh();
        }
    }
}
