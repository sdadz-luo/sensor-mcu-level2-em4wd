#ifndef SCREEN_H
#define SCREEN_H

/**
  * @file    screen.h
  * @brief   屏幕显示：IPS200PRO 最小自检界面（标题、中文、刷新计数、运行时间），
  *          由 app_main 按 20 Hz 调度刷新；正式仪表盘待各模块状态量就绪后替换
  * @author  sdadz-luo
  */

/* 初始化显示状态 */
void screen_init(void);

/* 由 app_main 以 20 Hz 周期调用：读取系统状态并刷新屏幕显示 */
void screen_update(void);

#endif /* SCREEN_H */
