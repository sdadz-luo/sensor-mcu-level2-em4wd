#ifndef APP_H
#define APP_H

/**
  * @file    app.h
  * @brief   遥控器应用层入口：初始化与主循环时间片调度
  * @author  sdadz-luo
  */

/* 初始化：引脚/时钟/外设由 CubeMX 的 MX_*_Init 先行完成；启动 ADC 采样、OLED、
   NRF24 PTX 与状态默认值；外设初始化失败不阻塞启动（主循环周期重试） */
void app_init(void);

/* 主循环调用（不阻塞、可反复调用）：10 ms 输入/状态/OLED 逐页刷新，
   20 ms 组帧无线发送与遥测解析（50 Hz），100 ms 重建显示内容 */
void app_main(void);

#endif /* APP_H */
