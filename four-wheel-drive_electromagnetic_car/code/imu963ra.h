#ifndef IMU963RA_H
#define IMU963RA_H

/**
  * @file    imu963ra.h
  * @brief   IMU963RA 驱动移植（SPI2：PB12 软件片选，PB13 SCK，PB14 MISO，
  *          PB15 MOSI，7.5 MHz，Mode 0）
  * @author  sdadz-luo
  */

#include <stdbool.h>

/* 初始化：校验 WHO_AM_I（0x0F 应为 0x6C），失败返回 false */
bool imu963ra_init(void);

/* 读取三轴加速度（g）与三轴角速度（dps），失败返回 false */
bool imu963ra_read(float acc_g[3], float gyro_dps[3]);

#endif /* IMU963RA_H */
