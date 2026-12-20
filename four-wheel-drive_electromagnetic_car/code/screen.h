#ifndef SCREEN_H
#define SCREEN_H

#include <stdbool.h>

/**
  * @file    screen.h
  * @brief   屏幕显示（仅非运行态使用）：IPS200PRO 启动页 + 阻塞式参数菜单
  * @author  sdadz-luo
  */

/* 初始化屏幕（方向、背光、标题位置、启动页）；失败返回 false。
   屏幕为发车必需外设；app_init 调用处当前不检查返回值，菜单内发送/创建失败由 screen_check_ok 进 Error_Handler() */
bool screen_init(void);

/* 阻塞式参数菜单（仅非运行态调用，app_main 首次进入/串口 stop 经 app_stop_to_menu() 调用）：
   进入时点亮背光并显示菜单，
   复用已创建的参数设置/传感器数据页；编辑直道/弯道速度与转向环 KP/KP2/KD/KD2（速度环参数
   不进菜单，只改 app_params.c 默认值），传感器数据只读页显示编码器/电磁原始与处理值，
   系统页保存到内部 Flash / 恢复默认；菜单是按键唯一使用场景，主菜单选“开始运行”后关闭背光
   并返回（运行期不使用按键、屏幕不再刷新） */
void screen_menu(void);

#endif /* SCREEN_H */
