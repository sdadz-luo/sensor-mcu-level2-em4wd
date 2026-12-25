/**
  * @file    isr.c
  * @brief   HAL 中断回调集中实现（TIM6 控制节拍、USART1 发送完成），转调各模块
  * @author  sdadz-luo
  */

#include "headline.h"

/* 转向环/电磁采样分频：每 2 拍（10 ms，100 Hz）一次 */
#define STEER_TICK_DIVIDER 2U

/* TIM6 5 ms 回调（中断上下文，抢占优先级 0，不打印/刷屏，只读写各模块缓存）
   顺序：编码器 →（每 2 拍）电磁解算 + 模式相关 10 ms 控制拍 → 5 ms 统一速度环；
   模式分派：IDLE 输出 PWM 0；TRACK 调转向环，REMOTE/HOLD 目标由外部写入；
   三种运行模式共用 ctrl_speed_update()（HOLD 每 10 ms 先经 app_hold_control_tick 算目标） */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    static uint32_t tick = 0U;
    AppMode mode;

    if (htim->Instance != TIM6) return;

    tick++;
    encoder_update();
    mode = g_app_mode;

    if (tick % STEER_TICK_DIVIDER == 0U)
    {
        em_track_update();
        if (mode == APP_MODE_TRACK)
        {
            ctrl_steer_update();
        }
        else if (mode == APP_MODE_HOLD)
        {
            app_hold_control_tick();
        }
    }

    if (mode != APP_MODE_IDLE)
    {
        ctrl_speed_update(); /* 循迹/遥控/定距跟随共用统一目标斜坡与四轮速度环 */
    }
    else
    {
        motor_stop_all();
    }
}

/* USART1 发送完成回调（中断上下文，优先级 2 低于 TIM6；串口只发送调试波形） */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != USART1) return;
    uart_tx_complete_isr();
}
