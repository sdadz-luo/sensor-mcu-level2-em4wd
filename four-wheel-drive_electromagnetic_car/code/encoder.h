#ifndef ENCODER_H
#define ENCODER_H

/**
  * @file    encoder.h
  * @brief   四路编码器：TIM5/3/4/8 编码器模式（TI12 四倍频）；
  *          FL/TIM5 为 32 位计数器，其余为 16 位
  * @author  sdadz-luo
  */

/* 编码器逻辑通道：FL=TIM5，FR=TIM3，BL=TIM4，BR=TIM8（与电机通道一一对应）；
   通道与车轮物理位置（前后/左右）的对应及正方向符号装车后标定 */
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

/* 5 ms 周期调用（TIM6 每拍）：读取计数增量并换算为线速度（m/s） */
void encoder_update(void);

/* 取最近一次 update 的线速度（m/s，正负对应轮子正反转） */
float encoder_get_speed(EncoderId id);

#endif /* ENCODER_H */
