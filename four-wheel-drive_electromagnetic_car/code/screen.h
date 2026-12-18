#ifndef SCREEN_H
#define SCREEN_H

/**
  * @file    screen.h
  * @brief   屏幕显示：IPS200PRO 最小自检界面 + 上电参数菜单
  * @author  sdadz-luo
  */

/* 初始化显示状态（创建自检/状态页） */
void screen_init(void);

/* 由 app_main 以 20 Hz 周期调用：读取系统状态并刷新屏幕显示 */
void screen_update(void);

/* 上电阻塞式参数菜单（极简菜单结构）：编辑直道/弯道速度与转向环
   KP/KP2/KD/KD2，传感器数据只读页显示编码器/电磁原始与处理值，
   系统页保存到内部 Flash / 恢复默认；主菜单选“开始运行”后返回 */
void screen_menu(void);

#endif /* SCREEN_H */
