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

/* 逻辑通道 = ADC1 扫描 Rank 顺序（PA2/INP14 → PA3/INP15 → PA4/INP18 → PA5/INP19）。
   通道与线圈物理位置（左右/内外）的对应及极性装车后才能确定，
   标定后写入参数表映射，代码不预设物理摆放 */
typedef enum
{
    EM_CH_0 = 0, /* Rank1：PA2 / INP14 */
    EM_CH_1,     /* Rank2：PA3 / INP15 */
    EM_CH_2,     /* Rank3：PA4 / INP18 */
    EM_CH_3      /* Rank4：PA5 / INP19 */
} EmTrackChannel;

/* 初始化：ADC 偏移 + 线性度硬件校准（ADC1 已由 CubeMX 配置，校准失败进 Error_Handler） */
void em_track_init(void);

/* 5 ms（200 Hz）调用：软件触发 ADC 采集四通道一次并更新归一化横偏结果 */
void em_track_update(void);

/* 取最近一次四通道原始 ADC 值（16 位，按 Rank 顺序写入 raw）
   成功返回 true；尚无有效采样时返回 false 且不改写 raw */
bool em_track_get_raw(uint16_t raw[EM_TRACK_CH_COUNT]);

/* 取最近一次 update 的横偏量 err = (组 A − 组 B) / (组 A + 组 B)，范围 [-1.0, 1.0]；
   组 A = CH0 + CH1、组 B = CH2 + CH3（逻辑 Rank 分组，不预设物理左右/极性，
   装车标定后由参数表映射）；尚无有效采样或总幅值为 0 时返回 0 */
float em_track_get_error(void);

#endif /* EM_TRACK_H */
