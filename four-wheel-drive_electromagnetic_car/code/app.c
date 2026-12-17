/**
  * @file    app.c
  * @brief   应用层入口：统一初始化序列与主循环任务调度
  * @author  sdadz-luo
  */

#include "headline.h"

/* 系统时钟目标：HSE 25 MHz → PLL1 → 480 MHz（CubeMX 配置） */
#define APP_SYS_CLK_HZ 480000000U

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
    ips200pro_init();
    screen_init();
    ctrl_init();

    /* 执行机构最后使能：PWM 初始占空比 0 */
    motor_init();

    /* 最后启动 TIM6 1 kHz 控制节拍中断（回调在 isr.c） */
    if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK) Error_Handler();

}

void app_main(void)
{
  
}
