#ifndef HEADLINE_H
#define HEADLINE_H

/**
  * @file    headline.h
  * @brief   统一 include 入口：HAL、标准库与全部模块头在此聚合，
  *          各 .c 只 include 本头文件（约定同参考工程 code/headline.h）
  * @author  sdadz-luo
  */

/* ---- 常用基础头 ---- */
#include "main.h"    /* CubeMX 主头：stm32h7xx_hal.h、引脚宏与 Error_Handler */
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

/* ---- CubeMX 生成外设头 ---- */
#include "adc.h"
#include "spi.h"     /* hspi2 / hspi3：SPI2、SPI3 句柄 */
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* ---- 模块头 ---- */
#include "app_params.h"
#include "pid.h"
#include "vofa.h"
#include "uart.h"
#include "encoder.h"
#include "motor.h"
#include "em_track.h"
#include "imu963ra.h"
#include "ips200pro.h"
#include "key.h"
#include "screen.h"
#include "ctrl.h"
#include "isr.h"
#include "app.h"

#endif /* HEADLINE_H */
