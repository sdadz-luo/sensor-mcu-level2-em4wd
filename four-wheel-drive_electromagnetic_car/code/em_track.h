#ifndef EM_TRACK_H
#define EM_TRACK_H

/**
  * @file    em_track.h
  * @brief   电磁循迹：ADC1 四通道（PA2–PA5 / INP14/15/18/19）200 Hz 采集、
  *          归一化与差和比横偏解算
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

#define EM_TRACK_CH_COUNT 4U

/* 通道顺序：CH1=左外(PA2/INP14)，CH2=左内(PA3/INP15)，
   CH3=右内(PA4/INP18)，CH4=右外(PA5/INP19) */
typedef enum
{
    EM_CH_LEFT_OUT = 0,
    EM_CH_LEFT_IN,
    EM_CH_RIGHT_IN,
    EM_CH_RIGHT_OUT
} EmTrackChannel;

/* 初始化：ADC 校准与首轮采样准备（ADC1 已由 CubeMX 配置） */
void em_track_init(void);

/* 200 Hz 调用：采集四通道一次并更新归一化结果 */
void em_track_update(void);

/* 取最近一次四通道原始 ADC 值（16 位） */
bool em_track_get_raw(uint16_t raw[EM_TRACK_CH_COUNT]);

/* 横偏量 err ∈ [-1.0, 1.0]（正负方向由安装极性与标定确定） */
float em_track_get_error(void);

#endif /* EM_TRACK_H */
