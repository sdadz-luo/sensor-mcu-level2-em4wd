/**
  * @file    encoder.c
  * @brief   四路编码器驱动：TIM5/TIM3/TIM4/TIM8 编码器模式（TI12 四倍频），
  *          每 5 ms 读取计数增量并换算真实速度（m/s，不舍入）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 编码器为轮趣 MG310P20 配套 GMR 编码器 500 线：500 ppr × TI12 四倍频 = 2000 计数/电机轴转，
   × 1:20.409 减速 = 40818 计数/车轮转；65 mm 轮周长 0.204204 m。
   3S 空载（约 750–851 rpm）5 ms 增量约 2551–2895 计数（PWM 85% 限幅约 2168–2461），
   单计数/5 ms ≈ 0.0010006 m/s（1 m/s ≈ 999.4 计数/5 ms） */
#define ENCODER_WHEEL_DIAMETER_M       0.065f   /* 轮径（m） */
#define ENCODER_PI                     3.14159265f
#define ENCODER_WHEEL_CIRCUMFERENCE_M  (ENCODER_PI * ENCODER_WHEEL_DIAMETER_M) /* 0.2042 m */
#define ENCODER_COUNTS_PER_WHEEL_REV   40818.0f /* 4×500×20.409 计数/车轮转 */
#define ENCODER_UPDATE_PERIOD_S        0.005f   /* encoder_update 调用周期（s） */
#define ENCODER_MPS_PER_COUNT \
    (ENCODER_WHEEL_CIRCUMFERENCE_M / (ENCODER_COUNTS_PER_WHEEL_REV * ENCODER_UPDATE_PERIOD_S))

/* 四路定时器句柄：下标顺序与 EncoderId 一致（FL=TIM5，FR=TIM3，BL=TIM4，BR=TIM8） */
static TIM_HandleTypeDef *const s_encoder_timers[ENCODER_COUNT] = {
    &htim5, &htim3, &htim4, &htim8};

/* 装车方向标定表（下标同 EncoderId）：+1 为默认相序，-1 翻转计数方向；
   编码器 A/B 相接反或安装方向与车轮前进相反时，手动改对应项为 -1 */
static const int8_t s_encoder_dir[ENCODER_COUNT] = {1, 1, 1, 1};

/* 上一次计数：TIM5 存 32 位计数，其余三路只用低 16 位 */
static uint32_t s_last_count[ENCODER_COUNT];

/* 最近一次 update 的计数增量（计数/5 ms）与真实速度（m/s）：TIM6 中断写、主循环/诊断读；
   单字对齐读写原子，volatile 防止跨函数读取被优化掉 */
static volatile int32_t s_delta_count[ENCODER_COUNT];
static volatile float s_speed_mps[ENCODER_COUNT];

void encoder_init(void)
{
    uint8_t i;

    for (i = 0U; i < ENCODER_COUNT; i++)
    {
        s_delta_count[i] = 0;
        s_speed_mps[i] = 0.0f;
        s_last_count[i] = 0U;

        /* 先清零计数再启动，初值不依赖上电前残留计数 */
        __HAL_TIM_SET_COUNTER(s_encoder_timers[i], 0U);
        (void)HAL_TIM_Encoder_Start(s_encoder_timers[i], TIM_CHANNEL_ALL);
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
               处理 65535→0 回绕；3S 满速增量约 2895 计数，远小于 int16 上限 32767
               （16 位计数器满速回绕周期约 113 ms，5 ms 读取安全） */
            delta = (int32_t)(int16_t)((uint16_t)count - (uint16_t)s_last_count[i]);
        }

        s_last_count[i] = count;
        s_delta_count[i] = (int32_t)s_encoder_dir[i] * delta;
        s_speed_mps[i] = (float)s_delta_count[i] * ENCODER_MPS_PER_COUNT;
    }
}

int32_t encoder_get_delta(EncoderId id)
{
    return s_delta_count[id];
}

float encoder_get_speed_mps(EncoderId id)
{
    return s_speed_mps[id];
}
