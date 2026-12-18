#ifndef EM_TRACK_H
#define EM_TRACK_H

/**
  * @file    em_track.h
  * @brief   电磁循迹：ADC1 四通道（PA2–PA5 / INP14/15/18/19）100 Hz 采集、
  *          每周期 5 轮采样去极值平均与差和比横偏解算
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

#define EM_TRACK_CH_COUNT 4U /* 电磁通道数，与 ADC1 扫描 Rank 数一致 */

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

/* 初始化：ADC 偏移 + 线性度硬件校准并使能 ADC（ADC1 已由 CubeMX 配置，校准/使能失败进 Error_Handler） */
void em_track_init(void);

/* 10 ms（100 Hz，与转向环同拍）调用：软件触发 ADC 连续 5 轮采集四通道，
   逐通道去掉 1 最大/1 最小后对剩余 3 次求平均，再更新归一化横偏结果；
   逐 Rank 有界自旋等待 EOC/EOS（不依赖 SysTick 计时的 HAL 超时）；
   任一轮失败则丢弃整批、横偏清零并标记无效（不保留旧误差） */
void em_track_update(void);

/* 取最近一次有效 5 轮采样去极值平均后的四通道值（16 位，预归一化，按 Rank 顺序写入 raw）
   当前无有效采样或最近一次采样失败返回 false 且不改写 raw */
bool em_track_get_raw(uint16_t raw[EM_TRACK_CH_COUNT]);

/* 取最近一次 update 的横偏量 err = (组 A − 组 B) / (组 A + 组 B)，范围 [-1.0, 1.0]；
   单端 ADC 原始值非负，差值比数学上不会越界（未做软件限幅）；
   组 A = CH0 + CH1、组 B = CH2 + CH3（逻辑 Rank 分组，不预设物理左右/极性，
   装车标定后由参数表映射）；尚无有效采样、采样失败或总幅值为 0 时返回 0 */
float em_track_get_error(void);

/* 最近一次 update 是否有效（完整 5 轮采样成功）；失效时 em_track_get_error() 为 0，
   控制层可据此决定是否降级/停车，而不是把 0 当成正常居中 */
bool em_track_is_valid(void);

#endif /* EM_TRACK_H */
