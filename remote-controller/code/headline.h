#ifndef HEADLINE_H
#define HEADLINE_H

/**
  * @file    headline.h
  * @brief   统一 include 入口：HAL、标准库与全部模块头在此聚合，
  *          各 .c 只 include 本头文件
  * @author  sdadz-luo
  */

/* ---- 常用基础头 ---- */
#include "main.h"    /* CubeMX 主头：stm32f1xx_hal.h、Error_Handler */ // IWYU pragma: export
#include <stdbool.h> // IWYU pragma: export
#include <stdint.h>  // IWYU pragma: export
#include <stddef.h>  // IWYU pragma: export
#include <string.h>  // IWYU pragma: export
#include <stdio.h>   // IWYU pragma: export
#include <stdarg.h>  // IWYU pragma: export
#include <math.h>    // IWYU pragma: export

/* ---- CubeMX 生成外设头 ---- */
#include "adc.h"  // IWYU pragma: export
#include "i2c.h"  /* hi2c1：I2C1（SSD1306 OLED） */ // IWYU pragma: export
#include "spi.h"  /* hspi2：SPI2（nRF24 PTX） */ // IWYU pragma: export
#include "gpio.h" // IWYU pragma: export

/* ---- 模块头 ---- */
#include "oled_font.h" // IWYU pragma: export
#include "oled.h"      // IWYU pragma: export
#include "key.h"       // IWYU pragma: export
#include "joystick.h"  // IWYU pragma: export
#include "proto.h"     // IWYU pragma: export
#include "nrf24.h"     // IWYU pragma: export
#include "app.h"       // IWYU pragma: export

#endif /* HEADLINE_H */
