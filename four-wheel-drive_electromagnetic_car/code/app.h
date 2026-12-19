#ifndef APP_H
#define APP_H

#include <stdbool.h>

/**
  * @file    app.h
  * @brief   应用层：初始化/主循环入口与运行态标志
  * @author  sdadz-luo
  */

/* 运行态：true=TIM6 执行控制环；false=菜单/停车态（保持采样，输出 PWM 0） */
extern volatile bool g_app_running;

void app_init(void);
void app_main(void);

#endif /* APP_H */
