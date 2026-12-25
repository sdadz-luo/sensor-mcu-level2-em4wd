#ifndef APP_H
#define APP_H

#include <stdbool.h>

/**
  * @file    app.h
  * @brief   应用层：运行模式状态机、初始化/主循环入口、菜单态无线轮询与定距跟随中断拍
  * @author  sdadz-luo
  */

/* 车端运行模式（数值与 proto.h 的 PROTO_MODE_* 一致，供遥测回报） */
typedef enum
{
    APP_MODE_IDLE = 0,   /* 菜单/停车态（保持采样，输出 PWM 0） */
    APP_MODE_TRACK = 1,  /* 循迹：仅菜单「开始运行」启动，运行期关屏且忽略遥控器命令 */
    APP_MODE_REMOTE = 2, /* 遥控（演示）：左右目标来自遥控器上行控制帧 */
    APP_MODE_HOLD = 3    /* 定距跟随（ToF 位置环演示）：按前方目标距离闭环 */
} AppMode;

/* 当前模式：TIM6 中断据此分派控制环（主循环写，中断只读） */
extern volatile AppMode g_app_mode;

void app_init(void);
void app_main(void);

/* 屏幕菜单阻塞循环每 ~10 ms 调用：轮询无线/ToF 并回报遥测；返回遥控器请求的目标模式
   （APP_MODE_REMOTE / APP_MODE_HOLD，无请求返回 APP_MODE_IDLE） */
AppMode app_menu_poll(void);

/* TIM6 10 ms 中断拍（仅 APP_MODE_HOLD 调用）：定距跟随位置环计算并写外部目标 */
void app_hold_control_tick(void);

#endif /* APP_H */
