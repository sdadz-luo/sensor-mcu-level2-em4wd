/**
  * @file    isr.c
  * @brief   HAL 中断回调集中实现（TIM6 控制节拍、USART1 收发），转调各模块
  * @author  sdadz-luo
  */

#include "headline.h"

/* 转向环/电磁采样分频：每 2 拍（10 ms，100 Hz）一次 */
#define STEER_TICK_DIVIDER 2U

/* TIM6 5 ms 回调（中断上下文，抢占优先级 0，不打印/刷屏，只读写各模块缓存）
   顺序：编码器 →（每 2 拍）电磁解算 +（运行态）转向 →（运行态）速度环；
   非运行态（菜单/停车）保持采样，仅输出 PWM 0 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    static uint32_t tick = 0U;

    if (htim->Instance != TIM6) return;

    tick++;
    encoder_update();

    if (tick % STEER_TICK_DIVIDER == 0U)
    {
        em_track_update();
        if (g_app_running)
        {
            ctrl_steer_update();
        }
    }

    if (g_app_running)
    {
        ctrl_speed_update();
    }
    else
    {
        motor_stop_all();
    }
}

/* USART1 回调（中断上下文，优先级 2 低于 TIM6） */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) return;
    uart_rx_complete_isr();
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) return;
    uart_tx_complete_isr();
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) return;
    uart_error_isr();
}
