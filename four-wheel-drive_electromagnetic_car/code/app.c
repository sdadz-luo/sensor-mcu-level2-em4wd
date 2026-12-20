/**
  * @file    app.c
  * @brief   应用层：初始化序列、运行态标志与主循环时间片调度
  * @author  sdadz-luo
  */

#include "headline.h"

#define APP_SYS_CLK_HZ      480000000U /* 系统时钟自检目标（HSE 25 MHz → PLL1） */
#define APP_DEBUG_PERIOD_MS 10U        /* 串口命令解析与 VOFA 发送周期（100 Hz） */

/* 开始运行关屏后的发车延时：留反应时间；期间 g_app_running=false，采样继续、PWM 0 */
#define APP_START_DELAY_MS 1000U

/* VOFA 通道 0–7 依次对应 CtrlDebug 的 8 个字段（0–3/6 为速度/差速 m/s），PC 端按此顺序绑定 */
#define APP_VOFA_CH_COUNT 8U

/* 串口命令行解析缓冲：单次读取块与行缓冲大小（含 '\0'） */
#define APP_CMD_RX_CHUNK  16U
#define APP_CMD_LINE_SIZE 16U

/* 运行态：TIM6 中断据此执行或跳过控制环（非运行态保持采样、输出 PWM 0） */
volatile bool g_app_running = false;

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

/* 串口文本行解析状态（主循环 100 Hz 调用；app_serial_reset 丢弃停机期间残留） */
static char s_cmd_line[APP_CMD_LINE_SIZE]; /* 当前行缓冲（含 '\0'） */
static uint8_t s_cmd_len = 0U;             /* 已收字节数 */
static bool s_cmd_overflow = false;        /* 超长行丢弃到下一个换行 */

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

/* 停车并进入菜单态：清运行标志、PWM 0；菜单“开始运行”返回（背光已关）后
   延时约 1 s，再按菜单参数 ctrl_init()、清空串口残留并恢复运行 */
static void app_stop_to_menu(void)
{
    g_app_running = false;
    motor_stop_all();

    screen_menu();
    HAL_Delay(APP_START_DELAY_MS); /* 期间采样继续、TIM6 保持 PWM 0 */
    ctrl_init();
    app_serial_reset();
    g_app_running = true;
}

/* 初始化序列：CubeMX 的 HAL/时钟/MX_*_Init 已由 main.c 完成，本函数在其后调用 */
void app_init(void)
{
    g_app_running = false;

    app_params_init(); /* 先加载参数，供各模块初始化使用 */
    uart_init();

    HAL_RCC_GetSysClockFreq();

    /* 屏幕为发车必需外设（菜单入口）：上电调用驱动显示启动页并进入参数菜单；
       菜单内屏幕发送/创建失败由 screen.c 直接进入 Error_Handler() */
    ips200pro_init();
    screen_init();

    encoder_init();
    em_track_init();
    imu963ra_init(); /* 失败不阻塞启动，控制环按陀螺 0 处理 */
    ctrl_init();
    motor_init();          /* 最后使能执行机构，PWM 初始 0 */

    HAL_TIM_Base_Start_IT(&htim6);
}

/* 主循环：首次必停在菜单；串口 stop 停车回菜单；其余为 10 ms 时间片慢任务
   （按键只在阻塞菜单中消费，运行期不使用按键） */
void app_main(void)
{
    static bool first_cycle = true;     /* 上电首拍先进入菜单 */
    static uint32_t key_last_ms = 0U;
    static uint32_t debug_last_ms = 0U;
    uint32_t now_ms;

    if (first_cycle)
    {
        first_cycle = false;
        app_stop_to_menu(); /* 阻塞菜单，返回时已进入运行态 */
        return;
    }

    now_ms = HAL_GetTick();

    /* 无符号差值比较，HAL_GetTick 回绕后仍正确；
       扫描仅维持按键状态机，按键事件只在 screen_menu() 中消费 */
    if (now_ms - key_last_ms >= KEY_SCAN_PERIOD_MS)
    {
        key_last_ms = now_ms;
        key_read();
    }

    if (now_ms - debug_last_ms >= APP_DEBUG_PERIOD_MS)
    {
        debug_last_ms = now_ms;
        if (g_app_running)
        {
            if (app_cmd_poll())
            {
                app_stop_to_menu();
                return;
            }
            app_vofa_send(); /* 仅发车后发送波形，菜单期间不发送 */
        }
    }
}
