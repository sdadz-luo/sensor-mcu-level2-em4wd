/**
  * @file    em_track.c
  * @brief   电磁四通道采集、横偏解算与归一化特征（10 ms 周期）：每周期 5 轮去极值平均
  * @author  sdadz-luo
  */

#include "headline.h"

/* 自旋上限：TIM6 中断（优先级0）内 HAL_GetTick 不推进，不能依赖 HAL 超时；
   480 MHz 下单 Rank 转换约 2 µs，上限内正常完成，异常返回 false */
#define EM_TRACK_ADC_EOC_SPIN_LIMIT 20000UL

/* 5 轮采样去掉 1 最大/1 最小后对剩余 3 轮求平均 */
#define EM_TRACK_SAMPLE_COUNT   5U
#define EM_TRACK_TRIM_DIVISOR   (EM_TRACK_SAMPLE_COUNT - 2U)

/* 幅值有效性判据初值（待实车标定）：总幅值低于下限视为丢线（约 0.025 V/通道）；
   单通道逼近 16 位满量程（65535）视为调理输出饱和削顶，读数非线性 */
#define EM_TRACK_SUM_MIN           2000.0f
#define EM_TRACK_ADC_SAT_THRESHOLD 65000U

/* TIM6 中断写、主循环/控制读；16/32 位对齐访问原子 */
static volatile uint16_t s_raw_adc[EM_TRACK_CH_COUNT];
static volatile float s_norm[EM_TRACK_CH_COUNT];
static volatile float s_sum;
static volatile float s_inner_ratio;
static volatile float s_track_error;
static volatile bool s_sample_valid; /* 最近一次 update 是否完整采完 5 轮 */
static volatile bool s_signal_valid; /* 幅值判据：总幅值下限 + 无通道饱和 */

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

/* 采样失败：清横偏与特征并置无效，避免沿用旧误差 */
static void em_track_sample_invalid(void)
{
    uint8_t i;

    s_track_error = 0.0f;
    s_sum = 0.0f;
    s_inner_ratio = 0.0f;
    s_sample_valid = false;
    s_signal_valid = false;
    for (i = 0U; i < EM_TRACK_CH_COUNT; i++)
    {
        s_raw_adc[i] = 0U;
        s_norm[i] = 0.0f;
    }
}

void em_track_init(void)
{
    em_track_sample_invalid();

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
    bool saturated = false;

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

    /* 逻辑分组 A=左组（左外+左内）、B=右组（右内+右外）；差和比抵消总幅值波动 */
    group_a = (float)raw[EM_CH_LEFT_OUTER] + (float)raw[EM_CH_LEFT_INNER];
    group_b = (float)raw[EM_CH_RIGHT_INNER] + (float)raw[EM_CH_RIGHT_OUTER];
    total = group_a + group_b;

    s_sum = total;
    if (total > 0.0f)
    {
        for (i = 0U; i < EM_TRACK_CH_COUNT; i++)
        {
            s_norm[i] = (float)raw[i] / total;
        }
        s_track_error = (group_a - group_b) / total;
    }
    else
    {
        for (i = 0U; i < EM_TRACK_CH_COUNT; i++) s_norm[i] = 0.0f;
        s_track_error = 0.0f; /* 全 0 时居中，避免除零 */
    }
    s_inner_ratio = s_norm[EM_CH_LEFT_INNER] + s_norm[EM_CH_RIGHT_INNER];

    for (i = 0U; i < EM_TRACK_CH_COUNT; i++)
    {
        if (raw[i] >= EM_TRACK_ADC_SAT_THRESHOLD) saturated = true;
    }
    s_signal_valid = true;
    if ((total < EM_TRACK_SUM_MIN) || saturated)
    {
        s_signal_valid = false;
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
    if (s_sample_valid && s_signal_valid)
    {
        return s_track_error;
    }
    return 0.0f;
}

bool em_track_is_valid(void)
{
    return s_sample_valid && s_signal_valid;
}

bool em_track_get_features(EmTrackFeatures *out)
{
    uint32_t primask;
    uint8_t i;
    bool sample_valid;

    if (out == NULL) return false;

    /* 与 TIM6 的 em_track_update 互斥，保证快照来自同一采样拍 */
    primask = __get_PRIMASK();
    __disable_irq();
    out->sum = s_sum;
    out->inner_ratio = s_inner_ratio;
    out->error = s_track_error;
    out->signal_valid = s_signal_valid;
    for (i = 0U; i < EM_TRACK_CH_COUNT; i++)
    {
        out->raw[i] = s_raw_adc[i];
        out->norm[i] = s_norm[i];
    }
    sample_valid = s_sample_valid;
    __set_PRIMASK(primask);
    return sample_valid;
}
