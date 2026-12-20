#ifndef IPS200PRO_H
#define IPS200PRO_H

/**
  * @file    ips200pro.h
  * @brief   IPS200PRO 协议屏驱动（移植自逐飞 zf_device_ips200pro，GPL-3.0 来源注记）：
  *          SPI3 半双工只发送（PB3 SCK、PB5 MOSI、PE10 CS、PE12 RST，30 MHz），
  *          无 MISO；PB4 输入上拉读取屏 INT 通讯就绪（每包前等待高，带超时）；
  *          覆盖全部写接口（全部组件与系统参数；读取类接口依赖 MISO，硬件上不可用，未移植）
  *
  *          返回约定：写操作返回 true 表示 SPI 发送成功（屏无应答，无法确认已执行）；
  *          创建类返回组件 ID（0 表示失败），ID 高字节为组件类型、低字节为序号。
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* RGB888 转 RGB565（组件颜色为 RGB565 值） */
#define IPS200PRO_RGB888_TO_RGB565(r8, g8, b8) \
    ((((uint16_t)(r8) >> 3) & 0x1FU) << 11 | (((uint16_t)(g8) >> 2) & 0x3FU) << 5 | \
     (((uint16_t)(b8) >> 3) & 0x1FU))

/* 字体大小：仅 16、20、24 号支持中文显示 */
typedef enum
{
    FONT_SIZE_12 = 0,
    FONT_SIZE_14,
    FONT_SIZE_16,
    FONT_SIZE_18,
    FONT_SIZE_20,
    FONT_SIZE_22,
    FONT_SIZE_24,
    FONT_SIZE_26,
    FONT_SIZE_28,
    FONT_SIZE_30,
    FONT_SIZE_32,
    FONT_SIZE_34,
    FONT_SIZE_36,
    FONT_SIZE_40,
} ips200pro_font_size_enum;

/* 组件颜色类型（颜色值为 RGB565；枚举名与取值沿用逐飞参考） */
typedef enum
{
    COLOR_FOREGROUND = 0,          /* 前景色（文字） */
    COLOR_BACKGROUND = 1,          /* 背景色 */
    COLOR_BORDER = 2,              /* 边线颜色 */
    COLOR_PAGE_SELECTED_TEXT = 3,  /* 选中页面标题文字 */
    COLOR_PAGE_SELECTED_BG = 4,    /* 选中页面标题背景 */
    COLOR_TABLE_SELECTED_BG = 5,   /* 表格选中背景 */
    COLOR_MRTER_INDICATOR = 6,     /* 仪表指针（名称沿用参考驱动拼写） */
    COLOR_MRTER_TICKS = 7,         /* 仪表刻度（名称沿用参考驱动拼写） */
    COLOR_CLOCK_HOUR = 8,          /* 指针时钟时针 */
    COLOR_CLOCK_MINUTE = 9,        /* 指针时钟分针 */
    COLOR_CLOCK_SECOND = 10,       /* 指针时钟秒针 */
    COLOR_CLOCK_TICKS = 11,        /* 指针时钟刻度 */
    COLOR_CALENDAR_YEAR = 12,      /* 日历年份 */
    COLOR_CALENDAR_WEEK = 13,      /* 日历星期 */
    COLOR_CALENDAR_TODAY = 14,     /* 日历今日 */
} ips200pro_widgets_color_type_enum;

/* 页面切换动画 */
typedef enum
{
    PAGE_ANIM_OFF = 0,
    PAGE_ANIM_ON = 1,
} ips200pro_page_animations_enum;

/* 文本标签长文本模式 */
typedef enum
{
    LABEL_AUTO = 0,         /* 自动换行 */
    LABEL_DOT = 1,          /* 末尾显示 ... */
    LABEL_SCROLL = 2,       /* 自动滚动 */
    LABEL_SCROLL_CIRCULAR = 3, /* 循环滚动 */
    LABEL_CLIP = 4,         /* 裁剪 */
} ips200pro_label_mode_enum;

/* 屏幕显示方向 */
typedef enum
{
    IPS200PRO_PORTRAIT = 0x01,     /* 竖屏 */
    IPS200PRO_PORTRAIT_180 = 0x02, /* 竖屏旋转 180° */
    IPS200PRO_CROSSWISE = 0x03,    /* 横屏 */
    IPS200PRO_CROSSWISE_180 = 0x04,/* 横屏旋转 180° */
} ips200pro_display_direction_enum;

/* 页面标题位置 */
typedef enum
{
    IPS200PRO_TITLE_LEFT = 0x00,
    IPS200PRO_TITLE_RIGHT = 0x01,
    IPS200PRO_TITLE_TOP = 0x02,
    IPS200PRO_TITLE_BOTTOM = 0x03,
} ips200pro_title_position_enum;

/* 中文编码格式 */
typedef enum
{
    IPS200PRO_FORMAT_GBK = 0x01,
    IPS200PRO_FORMAT_UTF8 = 0x02,
} ips200pro_format_enum;

/* 日历显示语言 */
typedef enum
{
    IPS200PRO_CALENDAR_CHINESE = 0x01,
    IPS200PRO_CALENDAR_ENGLISH = 0x02,
} ips200pro_calendar_mode_enum;

/* 仪表样式 */
typedef enum
{
    METER_ANGLE = 0x01, /* 角度指示仪表（0~360） */
    METER_SPEED = 0x02, /* 速度指示仪表（0~100） */
} ips200pro_meter_style_enum;

/* 时钟样式 */
typedef enum
{
    CLOCK_DIGITAL = 0x01, /* 数字时钟 */
    CLOCK_ANALOG = 0x02,  /* 指针时钟 */
} ips200pro_clock_style_enum;

/* 图像类型 */
typedef enum
{
    IMAGE_NULL = 0x00,      /* 不发送图像数据，仅通知屏更新叠加线条/矩形 */
    IMAGE_GRAYSCALE = 0x03, /* 8 位灰度图像 */
    IMAGE_RGB565 = 0x04,    /* RGB565 彩色图像（每像素 2 字节） */
} ips200pro_image_type_enum;

/* 图像叠加线条的数据类型 */
typedef enum
{
    IMAGE_LINE_TYPE_UINT8 = 0x01,  /* 坐标数组元素为 ips200pro_image_line_uint8_struct（每点 2 字节） */
    IMAGE_LINE_TYPE_UINT16 = 0x02, /* 坐标数组元素为 ips200pro_image_line_uint16_struct（每点 4 字节） */
} ips200pro_image_line_type_enum;

/* 图像叠加线条坐标：8 位 / 16 位版本 */
typedef struct
{
    uint8_t x; /* x 坐标（像素） */
    uint8_t y; /* y 坐标（像素） */
} ips200pro_image_line_uint8_struct;

typedef struct
{
    uint16_t x; /* x 坐标（像素） */
    uint16_t y; /* y 坐标（像素） */
} ips200pro_image_line_uint16_struct;

/* ---- 初始化与系统参数 ---- */

/* 初始化：RST 复位时序 + 设 UTF-8 编码、16 号字、优化开；返回 SPI 发送是否成功 */
bool ips200pro_init(void);

/* 设置系统日期 */
bool ips200pro_set_date(uint16_t year, uint8_t month, uint8_t day);

/* 设置系统时间（24 小时制） */
bool ips200pro_set_time(uint8_t hour, uint8_t minute, uint8_t second);

/* 设置组件父对象（child 挂到 parent 组件内） */
bool ips200pro_set_parent(uint16_t child_id, uint16_t parent_id);

/* 设置中文编码格式 */
bool ips200pro_set_format(ips200pro_format_enum format);

/* 设置背光亮度（1~255） */
bool ips200pro_set_backlight(uint8_t backlight);

/* 设置屏幕显示方向 */
bool ips200pro_set_direction(ips200pro_display_direction_enum dir);

/* 设置全局默认字体 */
bool ips200pro_set_default_font(ips200pro_font_size_enum font);

/* 设置图像优化（0 关闭、1 开启） */
bool ips200pro_set_optimize(uint8_t state);

/* 设置屏幕端 CRC 校验开关（0 关闭、1 开启）；包内 CRC 计算由编译宏 IPS200PRO_CRC_ENABLE 控制 */
bool ips200pro_set_crc_state(uint8_t crc_state);

/* ---- 组件通用操作（widgets_id 为创建接口返回的完整 ID） ---- */

/* 删除组件 */
bool ips200pro_delete_widgets(uint16_t widgets_id);

/* 设置组件字体 */
bool ips200pro_set_font(uint16_t widgets_id, ips200pro_font_size_enum font_size);

/* 设置组件颜色（color 为 RGB565 值） */
bool ips200pro_set_color(uint16_t widgets_id,
                         ips200pro_widgets_color_type_enum color_type,
                         uint16_t color);

/* 设置组件位置（左上角，像素） */
bool ips200pro_set_position(uint16_t widgets_id, int16_t x, int16_t y);

/* 设置组件隐藏（0 取消隐藏、1 隐藏） */
bool ips200pro_set_hidden(uint16_t widgets_id, uint8_t state);

/* ---- PAGE 页面 ---- */

/* 创建页面并切到该页；str 非空时同时设置页面标题；返回页面 ID，0=失败 */
uint16_t ips200pro_page_create(const char *str);

/* 切换页面 */
bool ips200pro_page_switch(uint16_t page_id, ips200pro_page_animations_enum anim_en);

/* 隐藏页面（page_id 传 0 表示全部页面） */
bool ips200pro_page_hidden(uint16_t page_id, uint8_t state);

/* 设置页面标题文字 */
bool ips200pro_page_set_title_name(uint16_t page_id, const char *str);

/* 设置标题显示位置与厚度（像素）；必须在创建页面之前调用才生效 */
bool ips200pro_page_set_title_position_width(ips200pro_title_position_enum title_position,
                                             uint8_t title_width);

/* ---- LABEL 文本标签 ---- */

/* 创建文本标签；返回组件 ID，0=失败 */
uint16_t ips200pro_label_create(int16_t x, int16_t y, uint16_t width, uint16_t height);

/* 文本标签格式化显示（不提供 %f 浮点支持，调用方用整数格式化） */
bool ips200pro_label_printf(uint16_t label_id, const char *format, ...);

/* 文本标签显示字符串 */
bool ips200pro_label_show_string(uint16_t label_id, const char *str);

/* 设置文本标签长文本模式 */
bool ips200pro_label_mode(uint16_t label_id, ips200pro_label_mode_enum mode);

/* ---- TABLE 表格 ---- */

/* 创建表格（row_num 行 × col_num 列）；返回组件 ID，0=失败 */
uint16_t ips200pro_table_create(int16_t x, int16_t y, uint16_t row_num, uint16_t col_num);

/* 表格单元格格式化显示（row/col 从 1 开始） */
bool ips200pro_table_cell_printf(uint16_t table_id, uint8_t row, uint8_t col,
                                 const char *format, ...);

/* 设置表格列宽（col 从 1 开始） */
bool ips200pro_table_set_col_width(uint16_t table_id, uint8_t col, uint16_t width);

/* 选中表格单元格（row 或 col 传 0 表示整行/整列，均传 0 取消选中） */
bool ips200pro_table_select(uint16_t table_id, uint8_t row, uint8_t col);

/* ---- METER 仪表 ---- */

/* 创建仪表（size 为直径像素，style 为样式）；返回组件 ID，0=失败 */
uint16_t ips200pro_meter_create(int16_t x, int16_t y, uint16_t size,
                                ips200pro_meter_style_enum style);

/* 设置仪表数值（角度 0~360；速度 0~100） */
bool ips200pro_meter_set_value(uint16_t meter_id, int16_t value);

/* ---- CLOCK 时钟 ---- */

/* 创建时钟（clock_size 为数字时钟字号或指针时钟直径）；返回组件 ID，0=失败 */
uint16_t ips200pro_clock_create(int16_t x, int16_t y, uint16_t clock_size,
                                ips200pro_clock_style_enum clock_type);

/* ---- PROGRESS_BAR 进度条 ---- */

/* 创建进度条（宽高相等为圆形，否则为条形）；返回组件 ID，0=失败 */
uint16_t ips200pro_progress_bar_create(int16_t x, int16_t y, uint16_t width, uint16_t height);

/* 设置进度条数值 */
bool ips200pro_progress_bar_set_value(uint16_t progress_bar_id,
                                      uint8_t start_value, uint8_t end_value);

/* ---- CALENDAR 日历（屏端仅允许一个） ---- */

/* 创建日历；返回组件 ID，0=失败 */
uint16_t ips200pro_calendar_create(int16_t x, int16_t y, uint16_t width, uint16_t height);

/* 设置日历显示年月与语言（year/month 传 0 表示使用屏当前日期） */
bool ips200pro_calendar_display(uint16_t year, uint8_t month,
                                ips200pro_calendar_mode_enum mode);

/* ---- WAVEFORM 波形图 ---- */

/* 创建波形图组件；返回组件 ID，0=失败 */
uint16_t ips200pro_waveform_create(int16_t x, int16_t y, uint16_t width, uint16_t height);

/* 添加波形数据点（line_id 从 1 开始，data 为点数值数组，color 为 RGB565） */
bool ips200pro_waveform_add_value(uint16_t waveform_id, uint8_t line_id,
                                  const uint16_t *data, uint16_t length, uint16_t color);

/* 设置波形图线条显示状态（0 隐藏、1 显示） */
bool ips200pro_waveform_line_state(uint16_t waveform_id, uint16_t line_id, uint16_t line_state);

/* 设置波形图线条类型（0 散点、1 连线） */
bool ips200pro_waveform_line_type(uint16_t waveform_id, uint8_t line_type);

/* 清空波形图数据 */
bool ips200pro_waveform_clear(uint16_t waveform_id);

/* ---- IMAGE 图像 ---- */

/* 创建图像组件；返回组件 ID，0=失败 */
uint16_t ips200pro_image_create(int16_t x, int16_t y, uint16_t width, uint16_t height);

/* 更新图像组件：image 为图像数据（灰度 1 字节/像素，RGB565 2 字节/像素），超 4080 字节自动分片；
   image 为空、宽高为 0 或 type=IMAGE_NULL 时只发通知包，用于刷新此前叠加的线条/矩形 */
bool ips200pro_image_display(uint16_t image_id, const void *image,
                             uint16_t width, uint16_t height,
                             ips200pro_image_type_enum image_type, uint8_t threshold);

/* 图像叠加线条（须在 image_display 之前调用；line_id 从 1 开始，最多 10 条） */
bool ips200pro_image_draw_line(uint16_t image_id, uint8_t line_id, const void *line_data,
                               uint16_t line_length, ips200pro_image_line_type_enum data_type,
                               uint16_t color);

/* 图像叠加矩形框（须在 image_display 之前调用；rectangle_id 从 1 开始，最多 5 个） */
bool ips200pro_image_draw_rectangle(uint16_t image_id, uint8_t rectangle_id,
                                    int16_t x, int16_t y,
                                    uint16_t rectangle_width, uint16_t rectangle_height,
                                    uint16_t color);

/* ---- CONTAINER 容器 ---- */

/* 创建容器组件；返回组件 ID，0=失败 */
uint16_t ips200pro_container_create(int16_t x, int16_t y, uint16_t width, uint16_t height);

/* 设置容器边线宽度与圆角半径 */
bool ips200pro_container_radius(uint16_t container_id, uint16_t border_width, uint16_t radius);

#endif /* IPS200PRO_H */
