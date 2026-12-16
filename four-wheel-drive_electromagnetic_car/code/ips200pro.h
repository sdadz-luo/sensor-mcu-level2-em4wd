#ifndef IPS200PRO_H
#define IPS200PRO_H

/**
  * @file    ips200pro.h
  * @brief   IPS200PRO 协议屏驱动移植（SPI3 半双工只发送：PB3 SCK，PB5 MOSI，
  *          PE10 片选，PE12 复位，30 MHz；INT 不接、不占用 PB4）
  * @author  sdadz-luo
  */

#include <stdbool.h>

/* 复位并初始化协议屏，失败返回 false */
bool ips200pro_init(void);

/* 刷新一帧调试显示（10–20 Hz，由 app 调度） */
void ips200pro_update(void);

#endif /* IPS200PRO_H */
