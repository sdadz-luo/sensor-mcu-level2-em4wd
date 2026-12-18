#ifndef SCREEN_H
#define SCREEN_H

#include <stdbool.h>

/**
  * @file    screen.h
  * @brief   屏幕显示：IPS200PRO 最小自检界面 + 主循环阻塞式参数菜单
  * @author  sdadz-luo
  */

/* 初始化显示状态（创建自检/状态页）；成功返回 true */
bool screen_init(void);

/* 屏幕是否初始化成功且发送链路正常：app_main 据此决定停车时是否进入菜单 */
bool screen_is_ready(void);

/* 由 app_main 以 20 Hz 周期调用：读取系统状态并刷新屏幕显示 */
void screen_update(void);

/* 阻塞式参数菜单（TIM6 运行中由 app_main 在停车锁存时进入，复用已创建的
   参数设置/传感器数据页）：编辑直道/弯道速度与转向环 KP/KP2/KD/KD2，
   传感器数据只读页显示编码器/电磁原始与处理值，系统页保存到内部 Flash / 恢复默认；
   主菜单选“开始运行”后解除停车锁存并返回主循环 */
void screen_menu(void);

#endif /* SCREEN_H */
