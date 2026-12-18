/**
  * @file    encoder.c
  * @brief   四路编码器驱动：TIM5/TIM3/TIM4/TIM8 编码器模式（TI12 四倍频），
  *          每 5 ms 读取原始计数增量（不做速度换算）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 编码器为轮趣 MG513P30 配套霍尔编码器：13 ppr × TI12 四倍频 = 52 计数/电机轴转，
   × 1:30 减速 = 1560 计数/车轮转；空载 366 rpm 时 5 ms 增量约 48 计数 */

/* 四路定时器句柄：下标顺序与 EncoderId 一致（FL=TIM5，FR=TIM3，BL=TIM4，BR=TIM8） */
static TIM_HandleTypeDef *const s_encoder_timers[ENCODER_COUNT] = {
    &htim5, &htim3, &htim4, &htim8};

/* 上一次计数：TIM5 存 32 位计数，其余三路只用低 16 位 */
static uint32_t s_last_count[ENCODER_COUNT];

/* 最近一次 update 的计数增量（计数/5 ms）：TIM6 中断写、主循环/诊断读；
   单字对齐读写原子，volatile 防止跨函数读取被优化掉 */
static volatile int32_t s_delta_count[ENCODER_COUNT];

void encoder_init(void)
{
    uint8_t i;

    for (i = 0U; i < ENCODER_COUNT; i++)
    {
        s_delta_count[i] = 0;
        s_last_count[i] = 0U;

        /* 先清零计数再启动：初值不依赖上电前残留计数；启动失败是硬件/配置
           致命故障，直接进入 Error_Handler，避免速度环读到 0 反馈后失控 */
        __HAL_TIM_SET_COUNTER(s_encoder_timers[i], 0U);
        if (HAL_TIM_Encoder_Start(s_encoder_timers[i], TIM_CHANNEL_ALL) != HAL_OK)
        {
            Error_Handler();
        }
        s_last_count[i] = __HAL_TIM_GET_COUNTER(s_encoder_timers[i]);
    }
}

void encoder_update(void)
{
    uint8_t i;

    for (i = 0U; i < ENCODER_COUNT; i++)
    {
        uint32_t count = __HAL_TIM_GET_COUNTER(s_encoder_timers[i]);
        int32_t delta;

        if (i == (uint8_t)ENCODER_FL)
        {
            /* TIM5 为 32 位计数器：无符号差值直接转有符号，天然处理回绕 */
            delta = (int32_t)(count - s_last_count[i]);
        }
        else
        {
            /* TIM3/TIM4/TIM8 为 16 位计数器：只取低 16 位做有符号差值，
               处理 65535→0 回绕；5 ms 满速增量约 48 计数，远小于 int16 上限 32767 */
            delta = (int32_t)(int16_t)((uint16_t)count - (uint16_t)s_last_count[i]);
        }

        s_last_count[i] = count;
        s_delta_count[i] = delta;
    }
}

int32_t encoder_get_delta(EncoderId id)
{
    if ((uint32_t)id >= (uint32_t)ENCODER_COUNT) return 0;
    return s_delta_count[id];
}
