/**
  * @file    em_track.c
  * @brief   电磁四通道采集与横偏解算（10 ms 周期）：每周期 5 轮去极值平均后差和比
  * @author  sdadz-luo
  */

#include "headline.h"

/* 自旋上限：TIM6 中断（优先级0）内 HAL_GetTick 不推进，不能依赖 HAL 超时；
   480 MHz 下单 Rank 转换约 2 µs，上限内正常完成，异常返回 false */
#define EM_TRACK_ADC_EOC_SPIN_LIMIT 20000UL

/* 5 轮采样去掉 1 最大/1 最小后对剩余 3 轮求平均 */
#define EM_TRACK_SAMPLE_COUNT   5U
#define EM_TRACK_TRIM_DIVISOR   (EM_TRACK_SAMPLE_COUNT - 2U)

/* TIM6 中断写、主循环/控制读；16/32 位对齐访问原子 */
static volatile uint16_t s_raw_adc[EM_TRACK_CH_COUNT];
static volatile float s_track_error;
static volatile bool s_sample_valid; /* 最近一次 update 是否完整有效 */

/* 有界自旋等待 ADC 标志 */
static bool em_track_adc_wait_flag(uint32_t flag)
{
    uint32_t guard = EM_TRACK_ADC_EOC_SPIN_LIMIT;

    while ((hadc1.Instance->ISR & flag) == 0U)
    {
        if (--guard == 0U) return false;
    }
    return true;
}

/* 触发一轮 4 Rank 扫描：ADC 保持使能只重启转换，逐 Rank 等 EOC 读值，最后等 EOS */
static bool em_track_adc_sample(uint16_t raw[EM_TRACK_CH_COUNT])
{
    uint8_t i;

    if (HAL_ADC_Start(&hadc1) != HAL_OK) return false;

    for (i = 0U; i < EM_TRACK_CH_COUNT; i++)
    {
        if (!em_track_adc_wait_flag(ADC_FLAG_EOC)) return false;
        raw[i] = (uint16_t)HAL_ADC_GetValue(&hadc1);
    }
    return em_track_adc_wait_flag(ADC_FLAG_EOS);
}

/* 逐通道去极值平均（5 取中间 3） */
static uint16_t em_track_trimmed_mean(
    const uint16_t samples[EM_TRACK_SAMPLE_COUNT][EM_TRACK_CH_COUNT], uint8_t channel)
{
    uint32_t sum = 0U;
    uint16_t min = 0xFFFFU;
    uint16_t max = 0U;
    uint8_t n;

    for (n = 0U; n < EM_TRACK_SAMPLE_COUNT; n++)
    {
        uint16_t value = samples[n][channel];

        sum += (uint32_t)value;
        if (value < min) min = value;
        if (value > max) max = value;
    }
    return (uint16_t)((sum - (uint32_t)min - (uint32_t)max) / EM_TRACK_TRIM_DIVISOR);
}

/* 采样失败：清横偏并置无效，避免沿用旧误差 */
static void em_track_sample_invalid(void)
{
    s_track_error = 0.0f;
    s_sample_valid = false;
}

void em_track_init(void)
{
    uint8_t i;

    em_track_sample_invalid();
    for (i = 0U; i < EM_TRACK_CH_COUNT; i++) s_raw_adc[i] = 0U;

    /* 16 位精度需硬件校准；失败说明 ADC 不可用，直接 Error_Handler */
    if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET_LINEARITY,
                                    ADC_SINGLE_ENDED) != HAL_OK)
    {
        Error_Handler();
    }

    /* 主循环上下文完成首次使能/启动（此后 TIM6 内只重启转换，避免 HAL 的超时等待） */
    if (HAL_ADC_Start(&hadc1) != HAL_OK) Error_Handler();
}

void em_track_update(void)
{
    uint16_t samples[EM_TRACK_SAMPLE_COUNT][EM_TRACK_CH_COUNT];
    uint16_t raw[EM_TRACK_CH_COUNT];
    uint8_t n;
    uint8_t i;
    float group_a;
    float group_b;
    float total;

    /* 连续 5 轮；任一轮失败则整批作废并置无效 */
    for (n = 0U; n < EM_TRACK_SAMPLE_COUNT; n++)
    {
        if (!em_track_adc_sample(samples[n]))
        {
            em_track_sample_invalid();
            return;
        }
    }

    for (i = 0U; i < EM_TRACK_CH_COUNT; i++)
    {
        raw[i] = em_track_trimmed_mean(samples, i);
    }

    for (i = 0U; i < EM_TRACK_CH_COUNT; i++) s_raw_adc[i] = raw[i];

    /* 逻辑分组 A=CH0+CH1、B=CH2+CH3（物理位置/极性装车标定）；
       差和比抵消总幅值波动，原始值非负故天然 ∈[-1,1] */
    group_a = (float)raw[EM_CH_0] + (float)raw[EM_CH_1];
    group_b = (float)raw[EM_CH_2] + (float)raw[EM_CH_3];
    total = group_a + group_b;

    if (total > 0.0f)
    {
        s_track_error = (group_a - group_b) / total;
    }
    else
    {
        s_track_error = 0.0f; /* 全 0 时居中，避免除零 */
    }

    s_sample_valid = true;
}

bool em_track_get_raw(uint16_t raw[EM_TRACK_CH_COUNT])
{
    uint8_t i;

    if (!s_sample_valid) return false;

    for (i = 0U; i < EM_TRACK_CH_COUNT; i++) raw[i] = s_raw_adc[i];
    return true;
}

float em_track_get_error(void)
{
    if (s_sample_valid)
    {
        return s_track_error;
    }
    return 0.0f;
}

bool em_track_is_valid(void)
{
    return s_sample_valid;
}
