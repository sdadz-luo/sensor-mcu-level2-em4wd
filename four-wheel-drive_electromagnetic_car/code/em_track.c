/**
  * @file    em_track.c
  * @brief   电磁循迹四通道采集与横偏解算：ADC1 扫描 4 Rank（PA2–PA5，16 位），
  *          5 ms 软件触发轮询采样，差和比得到归一化横偏量
  * @author  sdadz-luo
  */

#include "headline.h"

/* 四通道一轮转换约 10 µs（40 MHz ADC、64.5 周期采样 × 4 Rank），1 ms 超时留足余量 */
#define EM_TRACK_ADC_TIMEOUT_MS 1U

/* 最近一次采样的四路原始值（按 Rank 顺序）与归一化横偏量：
   TIM6 中断写、主循环/控制/诊断读；16 位与 32 位对齐读写原子 */
static volatile uint16_t s_raw_adc[EM_TRACK_CH_COUNT];
static volatile float s_track_error;
static volatile bool s_sample_valid;

/* 软件触发一轮四 Rank 扫描并逐 Rank 轮询读取（EOC_SINGLE_CONV 每 Rank 产生 EOC，
   读 DR 后硬件自动清 EOC；一轮结束后停 ADC，保证下一轮从 Rank1 重新开始） */
static bool em_track_adc_sample(uint16_t raw[EM_TRACK_CH_COUNT])
{
    uint8_t i;
    bool ok = true;

    if (HAL_ADC_Start(&hadc1) != HAL_OK) return false;

    for (i = 0U; i < EM_TRACK_CH_COUNT; i++)
    {
        if (HAL_ADC_PollForConversion(&hadc1, EM_TRACK_ADC_TIMEOUT_MS) != HAL_OK)
        {
            ok = false;
            break;
        }
        raw[i] = (uint16_t)HAL_ADC_GetValue(&hadc1);
    }

    (void)HAL_ADC_Stop(&hadc1);
    return ok;
}

void em_track_init(void)
{
    uint8_t i;

    s_sample_valid = false;
    s_track_error = 0.0f;
    for (i = 0U; i < EM_TRACK_CH_COUNT; i++) s_raw_adc[i] = 0U;

    /* 16 位模式精度依赖硬件校准（偏移 + 线性度）；校准要求 ADC 处于关闭状态。
       校准失败说明 ADC 硬件/时钟配置异常，电磁反馈不可用，直接进入 Error_Handler */
    if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET_LINEARITY,
                                    ADC_SINGLE_ENDED) != HAL_OK)
    {
        Error_Handler();
    }
}

void em_track_update(void)
{
    uint16_t raw[EM_TRACK_CH_COUNT];
    uint8_t i;
    float group_a;
    float group_b;
    float total;

    if (!em_track_adc_sample(raw)) return;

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
    return s_track_error;
}
