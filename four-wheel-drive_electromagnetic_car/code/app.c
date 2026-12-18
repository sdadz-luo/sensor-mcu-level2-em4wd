/**
  * @file    app.c
  * @brief   应用层入口：统一初始化序列与主循环任务调度
  * @author  sdadz-luo
  */

#include "headline.h"

/* 系统时钟目标：HSE 25 MHz → PLL1 → 480 MHz（CubeMX 配置） */
#define APP_SYS_CLK_HZ 480000000U

/* 主循环慢任务周期（SysTick 1 ms 时间片，不用阻塞延时）；
   按键扫描周期由 key.h 的 KEY_SCAN_PERIOD_MS（10 ms）定义 */
#define APP_SCREEN_PERIOD_MS 50U /* 屏幕刷新周期（20 Hz） */
#define APP_DEBUG_PERIOD_MS  10U /* 串口命令解析与 VOFA 波形发送周期（100 Hz） */

/* VOFA JustFloat 波形通道数：通道 0–7 依次对应 CtrlDebug 的 8 个字段
   （PC 端 VOFA+ 按此顺序绑定 8 个通道，改顺序需两端同步） */
#define APP_VOFA_CH_COUNT 8U

/* 串口文本行命令接收：每次从 RX 环形缓冲取出的字节数、单行缓冲大小（含 '\0'） */
#define APP_CMD_RX_CHUNK  16U
#define APP_CMD_LINE_SIZE 16U

/* 组装 8 通道诊断快照并经 USART1 发送一帧 JustFloat（主循环 100 Hz 调用） */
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

/* 串口文本行命令解析（主循环调用；中断只负责把字节放进 RX 环形缓冲）：
   行尾 '\n' 或 "\r\n"，当前仅识别 "stop"（停车）。
   处理结果不回显文本，避免文本字节混入只含 JustFloat 帧的发送流 */
static void app_cmd_poll(void)
{
    static char cmd_line[APP_CMD_LINE_SIZE];  /* 文本行缓冲（含结尾 '\0'） */
    static uint8_t cmd_len = 0U;              /* 当前行已收字节数 */
    static bool cmd_overflow = false;         /* 当前行超长：丢弃内容直到下一个换行重新同步 */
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
            cmd_line[cmd_len] = '\0';
            if (!cmd_overflow && (strcmp(cmd_line, "stop") == 0)) ctrl_request_stop();
            cmd_len = 0U;
            cmd_overflow = false;
            continue;
        }

        if (cmd_len < (APP_CMD_LINE_SIZE - 1U))
        {
            cmd_line[cmd_len] = c;
            cmd_len++;
        }
        else
        {
            cmd_overflow = true; /* 超长行丢弃内容，等到换行后重新同步 */
        }
    }
}

/**
  * @brief  用户层初始化序列
  * @note   CubeMX 生成的 HAL_Init / SystemClock_Config / PeriphCommonClock_Config /
  *         MX_*_Init 已在 main.c 完成，本函数在之后调用
  */
void app_init(void)
{
    bool screen_ok = false;

    /* 参数表先行，各模块 init 可取默认参数 */
    app_params_init();

    /* 调试串口先初始化，便于后续模块输出日志 */
    uart_init();

    /* 时钟自检：时钟不符时定时参数全部失效，直接进入错误处理 */
    if (HAL_RCC_GetSysClockFreq() != APP_SYS_CLK_HZ) Error_Handler();

    /* 输入、传感器、显示与控制模块（各模块内部调用 HAL 完成外设启动） */
    encoder_init();
    em_track_init();
    imu963ra_init();
    /* 屏幕为调试外设：初始化只校验 SPI 发送链路，失败不影响其余模块启动；
       屏幕可用时上电先置停车锁存，由主循环进入参数菜单，选“开始运行”后放行 */
    if (ips200pro_init()) screen_ok = screen_init();
    ctrl_init();
    if (screen_ok) ctrl_request_stop();

    /* 执行机构最后使能：PWM 初始占空比 0 */
    motor_init();

    /* 最后启动 TIM6 5 ms 控制节拍中断（回调在 isr.c） */
    if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK) Error_Handler();
}

/**
  * @brief  主循环：停车时进入参数菜单；否则按时间片执行慢速任务
  *         （按键扫描 10 ms、屏幕刷新 20 Hz、串口命令解析与 VOFA 波形发送 100 Hz）
  * @note   采样、解算与控制全部在 TIM6 5 ms 中断内完成；
  *         每次 while(1) 调一次，按 HAL_GetTick 时间片分频，不做阻塞延时
  */
void app_main(void)
{
    static uint32_t key_last_ms = 0U;    /* 上次按键扫描时刻（ms） */
    static uint32_t screen_last_ms = 0U; /* 上次屏幕刷新时刻（ms） */
    static uint32_t debug_last_ms = 0U;  /* 上次串口任务时刻（ms） */
    uint32_t now_ms = HAL_GetTick();

    /* 停车锁存（上电初始或串口 stop）且屏幕可用：进入阻塞式参数菜单；
       菜单期间 TIM6 保持采样，选“开始运行”退出时由 screen_menu() 解除停车锁存 */
    if (ctrl_is_stopped() && screen_is_ready())
    {
        screen_menu();
        return;
    }

    /* 用无符号差值判断周期：HAL_GetTick 约 49.7 天回绕后仍正确，无需清零 */
    if (now_ms - key_last_ms >= KEY_SCAN_PERIOD_MS)
    {
        key_last_ms = now_ms;
        key_read();
    }

    if (now_ms - screen_last_ms >= APP_SCREEN_PERIOD_MS)
    {
        screen_last_ms = now_ms;
        screen_update();
    }

    if (now_ms - debug_last_ms >= APP_DEBUG_PERIOD_MS)
    {
        debug_last_ms = now_ms;
        app_cmd_poll();
        app_vofa_send();
    }
}
