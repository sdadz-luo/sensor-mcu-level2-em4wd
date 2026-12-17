#ifndef SCREEN_H
#define SCREEN_H

/**
  * @file    screen.h
  * @brief   屏幕显示：汇总速度、电磁、模式等状态，由 app_main 按 20 Hz 调度刷新 IPS200PRO
  * @author  sdadz-luo
  */

/* 初始化显示状态 */
void screen_init(void);

/* 由 app_main 以 20 Hz 周期调用：读取系统状态并刷新屏幕显示 */
void screen_update(void);

#endif /* SCREEN_H */
