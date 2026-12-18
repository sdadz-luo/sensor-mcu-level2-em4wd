/**
  * @file    isr.c
  * @brief   中断回调集中：HAL 回调实现（TIM6 5 ms 控制节拍、USART1 收发），
  *          逻辑转调各模块
  * @author  sdadz-luo
  */

#include "headline.h"

/* TIM6 控制节拍 5 ms（PSC=239、ARR=4999 @ 1 MHz）；
   电磁采样解算与转向环每 STEER_TICK_DIVIDER 拍执行一次（2 拍 = 10 ms，100 Hz） */
#define STEER_TICK_DIVIDER 2U

/**
  * @brief  TIM6 更新中断回调：5 ms（200 Hz）控制节拍
  * @note   运行在中断上下文（抢占优先级 0，高于 USART1 通信中断），
  *         只做采样、解算与控制计算，不得打印或刷新屏幕。
  *         共享数据：各模块内部缓存由本回调更新、主循环只读；g_app_params 在本回调内只读。
  *         节拍顺序：读编码器 →（每 2 拍）电磁采样解算 →（未停车）双PD 转向与差速分配 → 速度环写 PWM
  *         停车锁存期间编码器与电磁采集保持运行，仅跳过转向/速度 PID 计算并输出 PWM 0
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    static uint32_t tick = 0U; /* 5 ms 节拍计数，用于转向环/电磁采样分频 */

    if (htim->Instance != TIM6) return;

    tick++;
    encoder_update();

    /* 电磁采样解算与转向环同拍（10 ms，100 Hz）：采样始终运行，
       停车锁存期间仅跳过转向计算（转向环与速度环 PID 均由 ctrl 层按锁存状态停算） */
    if (tick % STEER_TICK_DIVIDER == 0U)
    {
        em_track_update();
        if (!ctrl_is_stopped())
        {
            ctrl_steer_update();
        }
    }

    ctrl_speed_update();
}

/**
  * @brief  USART1 接收完成回调：单字节入 uart RX 环形缓冲并重新启动接收
  * @note   运行在中断上下文（USART1 抢占优先级 2，低于 TIM6，不会打断控制节拍）
  */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) return;
    uart_rx_complete_isr();
}

/**
  * @brief  USART1 发送完成回调：推进 uart TX 环形缓冲并续发下一段
  * @note   运行在中断上下文（USART1 抢占优先级 2，低于 TIM6）
  */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) return;
    uart_tx_complete_isr();
}

/**
  * @brief  USART1 错误回调：由 uart 模块按错误类型恢复接收
  * @note   运行在中断上下文（USART1 抢占优先级 2，低于 TIM6）
  */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) return;
    uart_error_isr();
}
