#ifndef TOF_H
#define TOF_H

/**
  * @file    tof.h
  * @brief   前置 ToF 驱动（JH-dT2510-I2C，VL53L3CX 探头，I2C2：PB10 SCL / PB11 SDA，
  *          XSHUT=PA8；GPIO1/INT=PC1 未使用；I2C 8 位写地址 0x52 = 7 位 0x29）
  *          基于 code/vl53l3cx/ 下的 ST VL53L3CX ULD 与 BSP 封装
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 单帧测距结果（单区域最多 4 个目标，取最近的有效目标） */
typedef struct
{
    int16_t distance_mm;  /* 最近有效目标距离（mm）；valid=false 时无效 */
    uint8_t target_count; /* 本帧检测到的目标数（0–4） */
    bool valid;           /* 至少一个目标 RangeStatus 为有效（0） */
} TofResult;

/* 初始化：XSHUT 复位 → 读 ID（0xEAAA）→ ULD 初始化（DataInit + 反射 SPAD 标定）
   → 配置 MEDIUM 距离模式、30 ms 测距周期 → 启动异步连续测距；
   失败返回 false 且不阻塞启动；主循环调用（内部有 HAL_Delay/HAL_GetTick 轮询） */
bool tof_init(void);

/* 非阻塞读取一帧新数据：有新数据返回 true 并更新 result（无有效目标时 valid=false）；
   暂无数据或 I2C 失败返回 false 且不改写 result；仅在主循环调用，不得在 TIM6 中断内调用 */
bool tof_read(TofResult *result);

/* 驱动是否已初始化成功 */
bool tof_is_ready(void);

#endif /* TOF_H */
