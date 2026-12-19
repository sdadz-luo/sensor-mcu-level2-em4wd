#ifndef ENCODER_H
#define ENCODER_H

/**
  * @file    encoder.h
  * @brief   四路编码器：TIM5/3/4/8 编码器模式（TI12 四倍频，MG310P20 GMR 500 线）；
  *          FL/TIM5 为 32 位计数器，其余为 16 位；每 5 ms 更新计数增量与真实速度（m/s）
  * @author  sdadz-luo
  */

#include <stdint.h>

/* 编码器逻辑通道：FL=TIM5，FR=TIM3，BL=TIM4，BR=TIM8（与电机通道一一对应）；
   通道与车轮物理位置/左右归属装车后在上层标定，计数方向在 encoder.c 方向表标定 */
typedef enum
{
    ENCODER_FL = 0,
    ENCODER_FR,
    ENCODER_BL,
    ENCODER_BR,
    ENCODER_COUNT
} EncoderId;

/* 初始化：启动四路编码器计数并清零初值 */
void encoder_init(void);

/* 5 ms 周期调用（TIM6 每拍）：读取计数增量并换算四轮真实速度（m/s） */
void encoder_update(void);

/* 取最近一次 update 的原始计数增量（单位：计数/5 ms；已按 encoder.c 方向标定表校正，
   正负对应车轮正/反转，方向标定在 encoder.c 手动修改）；用于低速/装车计数核对 */
int32_t encoder_get_delta(EncoderId id);

/* 取最近一次 update 的真实速度（m/s，未舍入；已按 encoder.c 方向表校正正负）。
   MG310P20 GMR 500 线：500 ppr × TI12 四倍频 × 1:20.409 = 40818 计数/车轮转；
   65 mm 轮 1 计数/5 ms ≈ 0.0010006 m/s（1 m/s ≈ 999.4 计数/5 ms） */
float encoder_get_speed_mps(EncoderId id);

#endif /* ENCODER_H */
