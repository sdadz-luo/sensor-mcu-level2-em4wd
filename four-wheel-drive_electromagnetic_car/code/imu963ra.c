/**
  * @file    imu963ra.c
  * @brief   IMU963RA 驱动移植（框架占位，待移植逐飞驱动）
  * @author  sdadz-luo
  */

#include "headline.h"

bool imu963ra_init(void)
{
    return false;
}

bool imu963ra_read(float acc_g[3], float gyro_dps[3])
{
    (void)acc_g;
    (void)gyro_dps;
    return false;
}
