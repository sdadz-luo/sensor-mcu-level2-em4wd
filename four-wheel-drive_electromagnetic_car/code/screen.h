#ifndef SCREEN_H
#define SCREEN_H

#include <stdbool.h>
#include "app.h"

/**
  * @file    screen.h
  * @brief   屏幕显示：IPS200PRO 启动页 + 阻塞式参数菜单（含模式选择子页）+ 演示模式运行页；
  *          循迹运行期关屏（背光 0、不刷新、不使用按键），遥控/定距跟随运行期保留显示
  * @author  sdadz-luo
  */

#define SCREEN_RUN_LINE_COUNT 5U  /* 演示模式运行页行数 */
#define SCREEN_RUN_LINE_SIZE  48U /* 运行页单行文本缓冲（含 '\0'） */

/* 初始化屏幕（方向、背光、标题位置、启动页）；失败返回 false。
   屏幕为发车必需外设；app_init 调用处当前不检查返回值，菜单内发送/创建失败由 screen_check_ok 进 Error_Handler() */
bool screen_init(void);

/* 阻塞式参数菜单（仅 APP_MODE_IDLE 非运行态调用）：点亮背光并显示菜单；主菜单含
   开始运行（循迹）/ 模式选择（子页：遥控模式 / 定距跟随 / 返回）/ 速度参数 / 转向环参数 /
   传感器数据 / 系统·保存；复用已创建的参数设置/传感器数据页；每拍轮询 app_menu_poll()
   处理遥控器模式请求。返回选择的运行模式（APP_MODE_TRACK/REMOTE/HOLD），不改变背光
   （由 app 调 screen_mode_enter 按模式关屏或切到运行页）；按键只在菜单/IDLE 使用 */
AppMode screen_menu(void);

/* 按模式切换运行显示：循迹关背光；遥控/定距跟随点亮背光并切到演示模式运行页（首次进入时创建）。
   返回 false 表示屏幕发送/创建失败（循迹由 app 决定 Error_Handler，演示模式可忽略） */
bool screen_mode_enter(AppMode mode);

/* 刷新演示模式运行页 5 行文本（仅 REMOTE/HOLD 主循环 10 Hz 调用）；返回 false 表示发送失败 */
bool screen_run_show(const char lines[SCREEN_RUN_LINE_COUNT][SCREEN_RUN_LINE_SIZE]);

#endif /* SCREEN_H */
