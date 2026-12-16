#ifndef SCREEN_H
#define SCREEN_H

/**
  * @file    screen.h
  * @brief   屏幕显示：汇总速度、电磁、模式等状态，按 10–20 Hz 刷新 IPS200PRO
  * @author  sdadz-luo
  */

/* 初始化显示状态 */
void screen_init(void);

/* 周期调用（10–20 Hz）：读取系统状态并刷新屏幕显示 */
void screen_update(void);

#endif /* SCREEN_H */
