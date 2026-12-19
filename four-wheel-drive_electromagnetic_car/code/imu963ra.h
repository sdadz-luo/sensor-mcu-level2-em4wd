#ifndef IMU963RA_H
#define IMU963RA_H

/**
  * @file    imu963ra.h
  * @brief   IMU963RA 六轴驱动（SPI2：PB12 软片选，PB13/14/15 SCK/MISO/MOSI，7.5 MHz）
  * @author  sdadz-luo
  */

#include <stdbool.h>

/* 初始化：软复位、校验 WHO_AM_I（0x6B，兼容 0x6C）、配置六轴量程/ODR/滤波；
   失败返回 false（重试有限次，不阻塞启动，控制环按陀螺 0 处理） */
bool imu963ra_init(void);

/* 读取三轴加速度（g）与三轴角速度（dps），一次突发取回；
   陀螺已扣 imu963ra.c 中的手动零偏常量，输出传感器原始轴（安装轴/符号装车标定）；
   未初始化或总线失败返回 false 且不改输出。有界轮询（约 15 µs），可在 TIM6 中断调用 */
bool imu963ra_read(float acc_g[3], float gyro_dps[3]);

/* 模块是否已初始化成功 */
bool imu963ra_is_ready(void);

#endif /* IMU963RA_H */
