#ifndef IMU963RA_H
#define IMU963RA_H

/**
  * @file    imu963ra.h
  * @brief   IMU963RA 六轴驱动（SPI2：PB12 软件片选，PB13 SCK，PB14 MISO，
  *          PB15 MOSI，7.5 MHz，Mode 0）；仅使用陀螺仪 + 加速度计，
  *          不移植磁力计（sensor hub）相关功能
  * @author  sdadz-luo
  */

#include <stdbool.h>

/* 初始化：软复位并校验 WHO_AM_I（LSM6DSR 为 0x6B，兼容 LSM6DSO 的 0x6C），
   配置六轴量程/ODR/滤波；失败返回 false（重试有限次，不阻塞启动） */
bool imu963ra_init(void);

/* 读取三轴加速度（g）与三轴角速度（dps），一次 12 字节突发同时取回六轴；
   输出为传感器原始轴，未做安装轴映射与符号翻转（装车后标定）；
   未初始化或 SPI 传输失败返回 false 且不改写输出数组。
   运行上下文：阻塞式传输约 15 µs（13 字节 @7.5 MHz）；正常可在 TIM6 控制中断中调用
   （NXP 项目即在 5 ms PIT 中断内阻塞读 IMU），但 HAL 的 SPI 超时依赖 HAL_GetTick，
   SysTick 优先级 15 不能抢占 TIM6 0：总线异常时超时不会到期。若在控制中断调用，
   需接受该故障阻塞风险，或改为有界等待/主循环读取缓存 */
bool imu963ra_read(float acc_g[3], float gyro_dps[3]);

/* 模块是否已初始化成功：供屏幕/控制层判断 IMU 在线状态 */
bool imu963ra_is_ready(void);

#endif /* IMU963RA_H */
