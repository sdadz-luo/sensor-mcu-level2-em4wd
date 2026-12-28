#ifndef KEY_H
#define KEY_H

/**
  * @file    key.h
  * @brief   按键扫描模块（源自知识库 模块/按键扫描.md）：四键状态机扫描，支持单击、双击、长按。
  *          长按/双击计时按固定调用周期 KEY_SCAN_PERIOD_MS（app_main 时间片与 screen_menu
  *          菜单循环均按 10 ms 调用）换算；按键事件只在参数菜单中消费，运行期不使用按键；
  *          软件两拍消抖（相邻两拍原始电平一致才更新，10 ms 扫描 → 20 ms 消抖），
  *          硬件另有 RC 滤波（见 主板设计方案 4.6），不占用定时器或中断；
  *          GPIO 移植层（PE2 上 / PE3 下 / PE4 左 / PE5 右，上拉低有效）见 key.c 顶部。
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

#define KEY_COUNT             4U     /* 按键数量（五向键中键未接） */
#define KEY_SCAN_PERIOD_MS    10U    /* key_read() 调用周期（ms） */
#define KEY_LONG_PRESS_MS     800U   /* 长按阈值（ms） */
#define KEY_DOUBLE_WINDOW_MS  250U   /* 双击窗口（ms） */

/* ============================================================
 *  状态枚举
 * ============================================================ */
enum
{
    KEY_STATE_IDLE        = 0, /* 等待按下 */
    KEY_STATE_PRESSED     = 1, /* 已按下，计时中 */
    KEY_STATE_WAIT_DOUBLE = 2  /* 第一击已松开，等第二击或窗口超时 */
};

/* ============================================================
 *  按键数据结构
 * ============================================================ */
struct keys
{
    uint8_t  state;          /* 状态机状态（KEY_STATE_xxx） */
    bool     key_sta;        /* 当前电平（0=按下，1=松开） */
    uint16_t time;           /* 按下计时（扫描周期数） */
    uint16_t double_time;    /* 双击窗口剩余时间（扫描周期数） */
    bool     double_pending; /* 本次按下是双击的第二击 */
    bool     single_flag;    /* 单击事件标志（读取后手动清零） */
    bool     double_flag;    /* 双击事件标志（读取后手动清零） */
    bool     long_flag;      /* 长按事件标志（读取后手动清零） */
    bool     long_triggered; /* 长按已触发标记（防重复） */
};

/* 四键状态数据，下标 0 上、1 下、2 左、3 右（与 key_pins 对应） */
extern struct keys key[KEY_COUNT];

/* 按键周期扫描：按 KEY_SCAN_PERIOD_MS 周期调用，更新状态并产生事件标志 */
void key_read(void);

#endif /* KEY_H */
