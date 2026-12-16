/**
  * @file    isr.c
  * @brief   中断回调集中：HAL 回调实现（TIM6 1 kHz 控制节拍、USART1、后续 ADC/DMA），
  *          逻辑转调各模块 on_xxx
  * @author  sdadz-luo
  */

#include "headline.h"

/* TIM6 1 kHz 控制节拍：待接入编码器更新、速度环与方向环分频调度 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    (void)htim;
}
