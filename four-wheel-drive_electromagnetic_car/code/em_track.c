/**
  * @file    em_track.c
  * @brief   电磁循迹四通道采集与横偏解算：ADC1 扫描 4 Rank（PA2–PA5，16 位），
  *          10 ms（100 Hz，与转向环同拍）软件触发轮询采样，每周期连续采 5 轮，
  *          逐通道去极值平均（去最大最小取中间 3 次均值）后差和比得到归一化横偏量
  * @author  sdadz-luo
  */

#include "headline.h"

/* 单 Rank EOC/EOS 自旋上限：480 MHz 下为数百微秒（单 Rank 转换约 2 µs，10 ms 周期内余量充足）。
   TIM6 抢占优先级 0 高于 SysTick 15，HAL_ADC_PollForConversion 基于 HAL_GetTick 的超时
   在 TIM6 中断内不会推进；故改用有界自旋等待 ADC 标志（读 DR 后硬件自动清 EOC） */
#define EM_TRACK_ADC_EOC_SPIN_LIMIT 20000UL

/* 每 10 ms 周期连续采样轮数与去极值后的平均次数（5 轮：去 1 最大、1 最小，剩 3 轮求平均） */
#define EM_TRACK_SAMPLE_COUNT   5U
#define EM_TRACK_TRIM_DIVISOR   (EM_TRACK_SAMPLE_COUNT - 2U)

/* 最近一次有效采样的四通道值（5 轮去极值平均后，预归一化，按 Rank 顺序）与归一化横偏量：
   TIM6 中断写、主循环/控制/诊断读；16 位与 32 位对齐读写原子 */
static volatile uint16_t s_raw_adc[EM_TRACK_CH_COUNT];
static volatile float s_track_error;
static volatile bool s_sample_valid; /* 最近一次 update 是否得到完整有效结果（失败清 0） */

/* 有界自旋等待指定 ADC 标志：返回 true 表示标志已置位，false 表示超过自旋上限 */
static bool em_track_adc_wait_flag(uint32_t flag)
{
    uint32_t guard = EM_TRACK_ADC_EOC_SPIN_LIMIT;

    while ((hadc1.Instance->ISR & flag) == 0U)
    {
        if (--guard == 0U) return false;
    }
    return true;
}

/* 软件触发一轮四 Rank 扫描：ADC 保持使能，只重启规则组转换并逐 Rank 自旋等待 EOC；
   读 DR 硬件自动清 EOC，4 次读 DR 后等 EOS 确认序列结束、ADSTART 已清零，
   下一轮采样可直接再次 HAL_ADC_Start */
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

/* 逐通道去极值平均：5 次采样去掉 1 个最大值与 1 个最小值，对剩余 3 次求平均 */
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

/* 采样失败：清除横偏并标记无效，避免控制层继续读到失败前的旧误差 */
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

    /* 16 位模式精度依赖硬件校准（偏移 + 线性度）；校准要求 ADC 处于关闭状态。
       校准失败说明 ADC 硬件/时钟配置异常，电磁反馈不可用，直接进入 Error_Handler */
    if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET_LINEARITY,
                                    ADC_SINGLE_ENDED) != HAL_OK)
    {
        Error_Handler();
    }

    /* 主循环上下文完成首次使能并启动一轮转换（此时 SysTick 正常推进 HAL 超时）；
       之后保持 ADC 使能，10 ms 中断内只重启转换，不调用 ADC_Enable/Disable 的超时等待 */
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

    /* 每个 10 ms 周期连续采 5 轮；任一轮异常则丢弃整批、清除旧误差并标记无效 */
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

    /* 逻辑分组：A = CH0 + CH1（Rank1/2），B = CH2 + CH3（Rank3/4）。
       通道↔线圈物理位置/极性装车后标定；差和比已对总幅值归一化，抵消供电/信号强度
       整体波动；各通道增益不一致的标定系数待装车横向扫描后加入参数表 */
    group_a = (float)raw[EM_CH_0] + (float)raw[EM_CH_1];
    group_b = (float)raw[EM_CH_2] + (float)raw[EM_CH_3];
    total = group_a + group_b;

    if (total > 0.0f)
    {
        /* 四路原始值为非负，差和比天然落在 [-1, 1] */
        s_track_error = (group_a - group_b) / total;
    }
    else
    {
        s_track_error = 0.0f; /* 四路全 0（未上电/断线）：输出居中，避免除零 */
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
    return s_sample_valid ? s_track_error : 0.0f;
}

bool em_track_is_valid(void)
{
    return s_sample_valid;
}
