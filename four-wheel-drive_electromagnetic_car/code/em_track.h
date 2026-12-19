#ifndef EM_TRACK_H
#define EM_TRACK_H

/**
  * @file    em_track.h
  * @brief   电磁四通道（ADC1 PA2–PA5）：10 ms 周期 5 轮去极值平均 + 差和比横偏
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

#define EM_TRACK_CH_COUNT 4U /* ADC1 Rank 顺序：CH0→PA2、CH1→PA3、CH2→PA4、CH3→PA5 */

/* 逻辑通道按 Rank 排列；通道↔线圈物理位置/极性装车后标定 */
typedef enum
{
    EM_CH_0 = 0,
    EM_CH_1,
    EM_CH_2,
    EM_CH_3
} EmTrackChannel;

/* 初始化：ADC 硬件校准并使能（失败进 Error_Handler） */
void em_track_init(void);

/* 10 ms 调用（TIM6 与转向环同拍）：5 轮 4 通道去极值平均后更新横偏；
   逐 Rank 有界自旋等 EOC/EOS；任一轮失败则丢弃整批并置无效 */
void em_track_update(void);

/* 取最近有效采样的四通道预归一化值（按 Rank 顺序）；无效返回 false */
bool em_track_get_raw(uint16_t raw[EM_TRACK_CH_COUNT]);

/* 横偏 err=(A−B)/(A+B)：A=CH0+CH1、B=CH2+CH3，∈[-1,1]；无有效采样或总幅值 0 返回 0 */
float em_track_get_error(void);

/* 最近一次 update 是否有效（仅按采样链路完整性判定，低幅值/饱和幅值判据延后；
   失效时横偏为 0，控制层据此降级） */
bool em_track_is_valid(void);

#endif /* EM_TRACK_H */
