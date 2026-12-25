#ifndef HEADLINE_H
#define HEADLINE_H

/**
  * @file    headline.h
  * @brief   统一 include 入口：HAL、标准库与全部模块头在此聚合，
  *          各 .c 只 include 本头文件（约定同参考工程 code/headline.h）
  * @author  sdadz-luo
  */

/* ---- 常用基础头 ---- */
#include "main.h"    /* CubeMX 主头：stm32h7xx_hal.h、引脚宏与 Error_Handler */ // IWYU pragma: export
#include <stdbool.h> // IWYU pragma: export
#include <stdint.h>  // IWYU pragma: export
#include <stddef.h>  // IWYU pragma: export
#include <string.h>  // IWYU pragma: export
#include <math.h>    // IWYU pragma: export
#include <stdarg.h>  // IWYU pragma: export
#include <stdio.h>   // IWYU pragma: export

/* ---- CubeMX 生成外设头 ---- */
#include "adc.h"     // IWYU pragma: export
#include "i2c.h"     /* hi2c2：I2C2（ToF）句柄 */ // IWYU pragma: export
#include "spi.h"     /* hspi1 屏 / hspi2 IMU / hspi3 NRF24 句柄 */ // IWYU pragma: export
#include "tim.h"     // IWYU pragma: export
#include "usart.h"   // IWYU pragma: export
#include "gpio.h"    // IWYU pragma: export

/* ---- 模块头 ---- */
#include "app_params.h" // IWYU pragma: export
#include "pid.h"        // IWYU pragma: export
#include "vofa.h"       // IWYU pragma: export
#include "uart.h"       // IWYU pragma: export
#include "encoder.h"    // IWYU pragma: export
#include "motor.h"      // IWYU pragma: export
#include "em_track.h"   // IWYU pragma: export
#include "imu963ra.h"   // IWYU pragma: export
#include "ips200pro.h"  // IWYU pragma: export
#include "nrf24.h"      // IWYU pragma: export
#include "vl53l3cx.h"   /* ST VL53L3CX ULD/BSP 接口（tof.c 使用） */ // IWYU pragma: export
#include "tof.h"        // IWYU pragma: export
#include "tof_hold.h"   /* 定距跟随位置环计算（tof 位置环演示） */ // IWYU pragma: export
#include "proto.h"      /* 无线 32 字节帧编解码（遥控器 <-> 车端） */ // IWYU pragma: export
#include "key.h"        // IWYU pragma: export
#include "screen.h"     // IWYU pragma: export
#include "ctrl.h"       // IWYU pragma: export
#include "isr.h"        // IWYU pragma: export
#include "app.h"        // IWYU pragma: export

#endif /* HEADLINE_H */
