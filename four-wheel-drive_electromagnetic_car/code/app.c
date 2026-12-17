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
#define APP_SCREEN_PERIOD_MS  50U   /* 屏幕刷新周期（20 Hz） */

/**
  * @brief  用户层初始化序列
  * @note   CubeMX 生成的 HAL_Init / SystemClock_Config / PeriphCommonClock_Config /
  *         MX_*_Init 已在 main.c 完成，本函数在之后调用
  */
void app_init(void)
{
    /* 参数表先行，各模块 init 可取默认参数 */
    app_params_init();

    /* 调试串口先初始化，便于后续模块输出日志 */
    uart_init();

    /* 时钟自检：时钟不符时定时参数全部失效，直接进入错误处理 */
    if (HAL_RCC_GetSysClockFreq() != APP_SYS_CLK_HZ) Error_Handler();

    /* 输入、传感器、显示与控制模块（各模块内部调用 HAL 完成外设启动） */
    key_init();
    encoder_init();
    em_track_init();
    imu963ra_init();
    /* 屏幕为调试外设：初始化只校验 SPI 发送链路，失败不影响其余模块启动 */
    if (ips200pro_init()) screen_init();
    ctrl_init();

    /* 执行机构最后使能：PWM 初始占空比 0 */
    motor_init();

    /* 最后启动 TIM6 5 ms 控制节拍中断（回调在 isr.c） */
    if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK) Error_Handler();
}

/**
  * @brief  主循环慢速任务：按键扫描（KEY_SCAN_PERIOD_MS，10 ms）、屏幕刷新（20 Hz）
  * @note   采样、解算与控制全部在 TIM6 5 ms 中断内完成；
  *         每次 while(1) 调一次，按 HAL_GetTick 时间片分频，不做阻塞延时
  */
void app_main(void)
{
    static uint32_t key_last_ms = 0U;
    static uint32_t screen_last_ms = 0U;
    uint32_t now_ms = HAL_GetTick();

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
}
