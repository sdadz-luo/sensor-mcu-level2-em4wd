/**
  * @file    joystick.c
  * @brief   双摇杆 ADC DMA 采样、归一化、死区与回中判定
  * @author  sdadz-luo
  */

#include "headline.h"

/* DMA 写入的四通道原始缓冲（volatile：DMA 外设异步写，CPU 每次读取需重新加载） */
static volatile uint16_t s_adc_raw[JOYSTICK_AXIS_COUNT];

static JoystickState s_state;

/* 单轴归一化：按实测端点 [raw_min, raw_max] 线性映射到 [-1, +1]（中心 2048）→ 限幅 ±1
   → 乘符号 → 中心死区内清零（死区含边界；外围无死区，推到端点即 ±1） */
static float joystick_normalize(uint16_t raw, float sign,
                                uint16_t raw_min, uint16_t raw_max)
{
    float half_range;
    float n;

    if ((float)raw >= JOYSTICK_ADC_CENTER)
    {
        half_range = (float)raw_max - JOYSTICK_ADC_CENTER;
    }
    else
    {
        half_range = JOYSTICK_ADC_CENTER - (float)raw_min;
    }
    if (half_range < 1.0f) half_range = 1.0f; /* 端点误填在中心同侧时防除零 */

    n = ((float)raw - JOYSTICK_ADC_CENTER) / half_range;
    if (n > 1.0f) n = 1.0f;
    if (n < -1.0f) n = -1.0f;
    n *= sign;
    if ((n <= JOYSTICK_DEADZONE) && (n >= -JOYSTICK_DEADZONE)) n = 0.0f;
    return n;
}

void joystick_init(void)
{
    uint8_t i;

    for (i = 0U; i < JOYSTICK_AXIS_COUNT; i++)
    {
        s_adc_raw[i] = 0U;
    }
    s_state.lh = 0.0f;
    s_state.lv = 0.0f;
    s_state.rh = 0.0f;
    s_state.rv = 0.0f;
    s_state.centered = true;

    /* 先做 ADC 上电校准再启动 DMA 连续采样（F1 校准接口只有句柄参数） */
    (void)HAL_ADCEx_Calibration_Start(&hadc1);
    (void)HAL_ADC_Start_DMA(&hadc1, (uint32_t *)(uintptr_t)&s_adc_raw[0], JOYSTICK_AXIS_COUNT);
}

void joystick_update(void)
{
    uint16_t raw_lh = s_adc_raw[JOYSTICK_AXIS_LH];
    uint16_t raw_lv = s_adc_raw[JOYSTICK_AXIS_LV];
    uint16_t raw_rh = s_adc_raw[JOYSTICK_AXIS_RH];
    uint16_t raw_rv = s_adc_raw[JOYSTICK_AXIS_RV];

    s_state.lh = joystick_normalize(raw_lh, JOYSTICK_SIGN_LH,
                                    JOYSTICK_LH_RAW_MIN, JOYSTICK_LH_RAW_MAX);
    s_state.lv = joystick_normalize(raw_lv, JOYSTICK_SIGN_LV,
                                    JOYSTICK_LV_RAW_MIN, JOYSTICK_LV_RAW_MAX);
    s_state.rh = joystick_normalize(raw_rh, JOYSTICK_SIGN_RH,
                                    JOYSTICK_RH_RAW_MIN, JOYSTICK_RH_RAW_MAX);
    s_state.rv = joystick_normalize(raw_rv, JOYSTICK_SIGN_RV,
                                    JOYSTICK_RV_RAW_MIN, JOYSTICK_RV_RAW_MAX);
    s_state.centered = (s_state.lh == 0.0f) && (s_state.lv == 0.0f)
                    && (s_state.rh == 0.0f) && (s_state.rv == 0.0f);
}

const JoystickState *joystick_get(void)
{
    return &s_state;
}
