#ifndef EM_TRACK_H
#define EM_TRACK_H

/**
  * @file    em_track.h
  * @brief   电磁四通道（ADC1 PA2–PA5，方案 C 线圈布局）：10 ms 周期 5 轮去极值平均
  *          + 循迹差和比 / 元素对占比与归一化特征
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

#define EM_TRACK_CH_COUNT 4U /* ADC1 Rank 顺序：CH0→PA2、CH1→PA3、CH2→PA4、CH3→PA5 */

/* 逻辑通道按 Rank 排列；与线圈物理位置的对应关系装车后按实车标定 */
typedef enum
{
    EM_CH_0 = 0,
    EM_CH_1,
    EM_CH_2,
    EM_CH_3
} EmTrackChannel;

/* 方案 C 线圈映射（安装见 docs/图片/线圈安装图.svg）：
   中间（内侧）左右向一对（轴线沿车体左右，感应水平分量 B_x）做循迹：CH1 左中 / CH2 右中；
   外侧前后向一对（轴线沿车体前后，感应水平分量 B_y）做元素预判：CH0 左外 / CH3 右外。
   物理排布从左到右：CH0 左外·前后向、CH1 左中·左右向、CH2 右中·左右向、CH3 右外·前后向。
   装车后核对物理通道与接线（OPM4A OUT1–OUT4 → H17 → PA2–PA5） */
#define EM_CH_TRACK_LEFT    EM_CH_1 /* 左中·左右向（循迹左） */
#define EM_CH_TRACK_RIGHT   EM_CH_2 /* 右中·左右向（循迹右） */
#define EM_CH_ELEMENT_LEFT  EM_CH_0 /* 左外·前后向（元素左） */
#define EM_CH_ELEMENT_RIGHT EM_CH_3 /* 右外·前后向（元素右） */

/* 电磁特征快照（10 ms 拍更新，TIM6 中断写、主循环经 em_track_get_features 临界区拷贝） */
typedef struct
{
    uint16_t raw[EM_TRACK_CH_COUNT]; /* 5 轮去极值平均后的四通道预归一化值（Rank 顺序） */
    float norm[EM_TRACK_CH_COUNT];   /* 归一化通道值 raw[i]/sum，四者和为 1（sum=0 时为 0） */
    float sum;                       /* 四通道总幅值（raw 计数之和） */
    float track_sum;                 /* 循迹对（左右向 CH1+CH2）幅值（raw 计数之和） */
    float element_sum;               /* 元素对（前后向 CH0+CH3）幅值（raw 计数之和） */
    float element_ratio;             /* 元素对占比 element_sum/sum，∈[0,1]（单侧口信号强弱的判据） */
    float element_side;              /* 元素对左右有符号差 (CH0−CH3)/(CH0+CH3)，∈[-1,1]：
                                        >0 左侧线圈强（左转），<0 右侧线圈强（右转）；element_sum=0 时为 0 */
    float element_imbalance;         /* 元素对左右不平衡度 |CH0−CH3|/(CH0+CH3)，∈[0,1]：
                                        十字两侧导线同时有信号（≈0），单侧口信号（圆环/直角弯，≈1）；
                                        element_sum=0 时为 0 */
    float error;                     /* 循迹差比和 (CH1−CH2)/(CH1+CH2)，∈[-1,1]；左右向对不反号，
                                        单调区约 |X|<sqrt(d²+h²)（d=22 mm、h≈75 mm 时约 ±7.8 cm）；
                                        track_sum 低于 g_app_params.em_sum_min 时为 0 */
    bool signal_valid;               /* 幅值判据：sum 不低于下限且无通道饱和（阈值取 g_app_params.em_sum_min / em_adc_sat_threshold，默认值在 app_params.c、待实车标定） */
} EmTrackFeatures;

/* 初始化：ADC 硬件校准并使能（失败进 Error_Handler） */
void em_track_init(void);

/* 10 ms 调用（TIM6 与转向环同拍）：5 轮 4 通道去极值平均后更新循迹差和比、元素对占比与特征；
   逐 Rank 有界自旋等 EOC/EOS；任一轮失败则丢弃整批并置无效 */
void em_track_update(void);

/* 取最近有效采样的四通道预归一化值（按 Rank 顺序）；采样链路无完整数据返回 false */
bool em_track_get_raw(uint16_t raw[EM_TRACK_CH_COUNT]);

/* 横偏 err=(CH1−CH2)/(CH1+CH2)（循迹左右向一对），∈[-1,1]；
   无有效采样、幅值判据无效或循迹对幅值低于 em_sum_min 返回 0 */
float em_track_get_error(void);

/* 最近一拍是否可信：采样链路完整且幅值判据有效（阈值取自 g_app_params，默认值在 app_params.c；
   低幅值丢线/饱和削顶判无效，失效时横偏为 0；供屏幕传感器页显示，控制层按 sum < em_sum_min
   连续拍数停车，不使用饱和判据） */
bool em_track_is_valid(void);

/* 拷贝最近一拍的特征快照（主循环/控制中断调用，内部短临界区）；采样链路无完整数据返回 false */
bool em_track_get_features(EmTrackFeatures *out);

#endif /* EM_TRACK_H */
