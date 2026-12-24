/**
  * @file    ips200pro.c
  * @brief   IPS200PRO 协议屏驱动（移植自逐飞 zf_device_ips200pro，GPL-3.0 来源注记）：
  *          SPI1 半双工只发送，软件 CS（PE10）/RST（PE12），PB4 输入上拉读取屏 INT 通讯就绪
  *          （每包发送前等待 INT 高，带超时），不读取 MISO；覆盖全部写接口（全部组件与系统参数；
  *          读取类接口依赖 MISO，硬件上不可用，未移植）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 片选/复位/INT 引脚（CubeMX 已配推挽输出/输入上拉，INT 为普通 GPIO 轮询、非 EXTI） */
#define IPS200PRO_CS_PORT   GPIOE
#define IPS200PRO_CS_PIN    GPIO_PIN_10
#define IPS200PRO_RST_PORT  GPIOE
#define IPS200PRO_RST_PIN   GPIO_PIN_12
#define IPS200PRO_INT_PORT  GPIOB
#define IPS200PRO_INT_PIN   GPIO_PIN_4

/* 时序与协议限制 */
#define IPS200PRO_SPI_TIMEOUT_MS   100U  /* 单次发送超时；30 MHz 下 4 KB 约 1.1 ms */
#define IPS200PRO_RST_LOW_MS       5U    /* 复位低电平保持（参考驱动时序） */
#define IPS200PRO_RST_HIGH_MS      20U   /* 复位释放后延时（之后由 INT 等待保证屏就绪） */
#define IPS200PRO_INT_TIMEOUT_MS   300U  /* INT 就绪等待超时（覆盖屏复位启动；超时返回失败不发送） */
#define IPS200PRO_PACKET_MAX_BYTES 4096U /* 单包协议上限（参考驱动 IPS200PRO_SPI_LENGTH） */
#define IPS200PRO_HEADER_BYTES     8U    /* 包头长度：cmd1、cmd2、CRC、组件 ID、4 字节总长 */
#define IPS200PRO_FIXED_MAX_BYTES  12U   /* 定长数据最长 12 字节（图像矩形 6×2 字节） */
#define IPS200PRO_PRINTF_BUF_SIZE  64U   /* 格式化字符串共享缓冲大小（字节） */

/* CRC 模式开关：0 关闭（参考驱动默认）；置 1 后每个包头带 CRC8，并在初始化末尾通知屏启用 */
#define IPS200PRO_CRC_ENABLE       0

/* 组件数量上限（ID 高字节放组件类型、低字节放序号） */
#define IPS200PRO_MAX_ID_PAGE         10U
#define IPS200PRO_MAX_ID_LABEL        50U
#define IPS200PRO_MAX_ID_TABLE        20U
#define IPS200PRO_MAX_ID_METER        2U
#define IPS200PRO_MAX_ID_CLOCK        1U
#define IPS200PRO_MAX_ID_PROGRESS_BAR 10U
#define IPS200PRO_MAX_ID_WAVEFORM     5U
#define IPS200PRO_MAX_ID_IMAGE        5U
#define IPS200PRO_MAX_ID_IMAGE_LINE   10U
#define IPS200PRO_MAX_ID_IMAGE_RECTANGLE 5U
#define IPS200PRO_MAX_ID_CONTAINER    5U

/* command1：命令大类 / 组件类型（协议固定值，以下命令码与逐飞参考实现一致） */
#define IPS200PRO_CMD_PARAMETER_SET     0x01U
#define IPS200PRO_CMD_WIDGET_PAGE       0x10U
#define IPS200PRO_CMD_WIDGET_LABEL      0x11U
#define IPS200PRO_CMD_WIDGET_TABLE      0x12U
#define IPS200PRO_CMD_WIDGET_METER      0x13U
#define IPS200PRO_CMD_WIDGET_CLOCK      0x14U
#define IPS200PRO_CMD_WIDGET_BAR        0x15U
#define IPS200PRO_CMD_WIDGET_CALENDAR   0x16U
#define IPS200PRO_CMD_WIDGET_WAVEFORM   0x17U
#define IPS200PRO_CMD_WIDGET_IMAGE      0x18U
#define IPS200PRO_CMD_WIDGET_CONTAINER  0x19U

/* command2：系统参数子命令（command1 = PARAMETER_SET） */
#define IPS200PRO_SYS_CMD_DATE          0x01U
#define IPS200PRO_SYS_CMD_TIME          0x02U
#define IPS200PRO_SYS_CMD_PARENT        0x03U
#define IPS200PRO_SYS_CMD_FORMAT        0x04U
#define IPS200PRO_SYS_CMD_BACKLIGHT     0x05U
#define IPS200PRO_SYS_CMD_DIRECTION     0x06U
#define IPS200PRO_SYS_CMD_CRC_STATE     0x07U
#define IPS200PRO_SYS_CMD_FONT_SIZE     0x08U
#define IPS200PRO_SYS_CMD_OPTIMIZE      0x09U

/* command2：通用组件子命令（command1 = 组件类型） */
#define IPS200PRO_COMMON_CMD_CREATE     0x01U
#define IPS200PRO_COMMON_CMD_DELETE     0x02U
#define IPS200PRO_COMMON_CMD_FONT       0x03U
#define IPS200PRO_COMMON_CMD_COLOR      0x04U
#define IPS200PRO_COMMON_CMD_VALUE      0x05U
#define IPS200PRO_COMMON_CMD_POSITION   0x06U
#define IPS200PRO_COMMON_CMD_HIDDEN     0x07U

/* command2：各组件专用子命令 */
#define IPS200PRO_PAGE_CMD_SWITCH       0x10U
#define IPS200PRO_PAGE_CMD_TITLE        0x11U
#define IPS200PRO_LABEL_CMD_LONG_MODE   0x10U
#define IPS200PRO_TABLE_CMD_COL_WIDTH   0x10U
#define IPS200PRO_TABLE_CMD_SELECT      0x11U
#define IPS200PRO_WAVEFORM_CMD_LINE_STATE 0x10U
#define IPS200PRO_WAVEFORM_CMD_LINE_TYPE  0x11U
#define IPS200PRO_WAVEFORM_CMD_CLEAR      0x12U
#define IPS200PRO_IMAGE_CMD_DRAW_LINE     0x10U
#define IPS200PRO_IMAGE_CMD_DRAW_RECTANGLE 0x11U

/* 本地组件序号：每次初始化复位屏幕后清零，与屏内组件一一对应 */
static uint8_t ips200pro_page_num = 0U;
static uint8_t ips200pro_label_num = 0U;
static uint8_t ips200pro_table_num = 0U;
static uint8_t ips200pro_meter_num = 0U;
static uint8_t ips200pro_clock_num = 0U;
static uint8_t ips200pro_progress_bar_num = 0U;
static uint8_t ips200pro_waveform_num = 0U;
static uint8_t ips200pro_image_num = 0U;
static uint8_t ips200pro_container_num = 0U;

/* 格式化共享缓冲：驱动只在初始化与主循环调用，不重入（不在中断上下文使用） */
static char ips200pro_printf_buffer[IPS200PRO_PRINTF_BUF_SIZE];

static void ips200pro_put_u16_le(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t)(value & 0xFFU);
    dst[1] = (uint8_t)((value >> 8) & 0xFFU);
}

static void ips200pro_put_u32_le(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)(value & 0xFFU);
    dst[1] = (uint8_t)((value >> 8) & 0xFFU);
    dst[2] = (uint8_t)((value >> 16) & 0xFFU);
    dst[3] = (uint8_t)((value >> 24) & 0xFFU);
}

#if (IPS200PRO_CRC_ENABLE != 0)
/* CRC8（多项式 0x07，初值 0）；参考实现约定只覆盖包头 + 定长字段，不含变长负载 */
static uint8_t ips200pro_crc8(const uint8_t *data, uint32_t length)
{
    uint8_t crc = 0U;
    for (uint32_t i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 0x80U) != 0U)
            {
                crc = (uint8_t)((crc << 1) ^ 0x07U);
            }
            else
            {
                crc = (uint8_t)(crc << 1);
            }
        }
    }
    return crc;
}
#endif

/* 发送前等待屏 INT 通讯就绪（高电平才可发送数据）：GPIO 输入上拉轮询，不使能 EXTI；
   驱动只在主循环上下文调用，HAL_GetTick 正常计时；超时返回 false 不发送 */
static bool ips200pro_wait_ready(void)
{
    uint32_t start = HAL_GetTick();

    while (HAL_GPIO_ReadPin(IPS200PRO_INT_PORT, IPS200PRO_INT_PIN) == GPIO_PIN_RESET)
    {
        if ((uint32_t)(HAL_GetTick() - start) >= IPS200PRO_INT_TIMEOUT_MS)
        {
            return false;
        }
        HAL_Delay(1); /* 每 1 ms 查一次 INT，等待期间让出主循环 */
    }
    return true;
}

/* 阻塞发送一段字节；调用方负责片选 */
static bool ips200pro_spi_send(const uint8_t *data, uint32_t length)
{
    return HAL_SPI_Transmit(&hspi1, data, (uint16_t)length, IPS200PRO_SPI_TIMEOUT_MS) == HAL_OK;
}

/**
  * @brief  发送一条协议包：8 字节头 + 定长数据 + 变长负载（整包期间 CS 保持低）
  * @param  cmd1/command1，cmd2/command2，widget_id/组件 ID 低字节
  * @param  fixed/fixed_len 定长数据（<= IPS200PRO_FIXED_MAX_BYTES，字节已按小端排好）
  * @param  payload/payload_len 变长负载（字符串或波形数组）
  * @note   包头长度字段为整包字节数（8 + fixed_len + payload_len），与参考驱动一致；
  *         每包前等待 PB4 INT 高（屏就绪）再发送，INT 超时返回 false；INT 非应答，
  *         返回 true 仅表示已等到就绪并完成 SPI 发送
  */
static bool ips200pro_send_packet(uint8_t cmd1, uint8_t cmd2, uint8_t widget_id,
                                  const uint8_t *fixed, uint8_t fixed_len,
                                  const uint8_t *payload, uint32_t payload_len)
{
    uint8_t frame[IPS200PRO_HEADER_BYTES + IPS200PRO_FIXED_MAX_BYTES];

    if (fixed_len > IPS200PRO_FIXED_MAX_BYTES)
    {
        return false;
    }

    uint32_t total_len = (uint32_t)IPS200PRO_HEADER_BYTES + (uint32_t)fixed_len + payload_len;
    if (total_len > IPS200PRO_PACKET_MAX_BYTES)
    {
        return false;
    }

    if (!ips200pro_wait_ready())
    {
        return false;
    }

    frame[0] = cmd1;
    frame[1] = cmd2;
    frame[2] = 0U; /* 未启用 CRC 时该字段固定填 0 */
    frame[3] = widget_id;
    ips200pro_put_u32_le(&frame[4], total_len);
    if (fixed_len > 0U)
    {
        memcpy(&frame[IPS200PRO_HEADER_BYTES], fixed, fixed_len);
    }
#if (IPS200PRO_CRC_ENABLE != 0)
    frame[2] = ips200pro_crc8(frame, (uint32_t)IPS200PRO_HEADER_BYTES + (uint32_t)fixed_len);
#endif

    HAL_GPIO_WritePin(IPS200PRO_CS_PORT, IPS200PRO_CS_PIN, GPIO_PIN_RESET);
    bool ok = ips200pro_spi_send(frame, (uint32_t)IPS200PRO_HEADER_BYTES + (uint32_t)fixed_len);
    if (ok && (payload_len > 0U))
    {
        ok = ips200pro_spi_send(payload, payload_len);
    }
    HAL_GPIO_WritePin(IPS200PRO_CS_PORT, IPS200PRO_CS_PIN, GPIO_PIN_SET);
    return ok;
}

/* 格式化字符串后发送（供 label_printf / table_cell_printf 共用） */
static bool ips200pro_send_formatted(uint8_t cmd1, uint8_t cmd2, uint8_t widget_id,
                                     const uint8_t *fixed, uint8_t fixed_len,
                                     const char *format, va_list args)
{
    if (format == NULL)
    {
        return false;
    }

    int len = vsnprintf(ips200pro_printf_buffer, sizeof(ips200pro_printf_buffer), format, args);
    if (len < 0)
    {
        return false;
    }

    /* vsnprintf 返回“本应写入的长度”，超长时钳位到实际缓冲内容，避免越界发送 */
    uint32_t send_len = (uint32_t)len;
    if (send_len >= IPS200PRO_PRINTF_BUF_SIZE)
    {
        send_len = (uint32_t)(IPS200PRO_PRINTF_BUF_SIZE - 1U);
    }

    return ips200pro_send_packet(cmd1, cmd2, widget_id, fixed, fixed_len,
                                 (const uint8_t *)ips200pro_printf_buffer, send_len);
}

/* 创建组件：坐标与宽高共 4 个 int16/uint16 定长字段 */
static bool ips200pro_create_widgets(uint16_t widgets_id,
                                     int16_t x, int16_t y, uint16_t width, uint16_t height)
{
    /* 参考驱动约定：页面未创建前只允许创建 PAGE 组件 */
    if ((ips200pro_page_num == 0U) && ((widgets_id >> 8) != IPS200PRO_CMD_WIDGET_PAGE))
    {
        return false;
    }

    uint8_t fixed[8];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)x);
    ips200pro_put_u16_le(&fixed[2], (uint16_t)y);
    ips200pro_put_u16_le(&fixed[4], width);
    ips200pro_put_u16_le(&fixed[6], height);

    return ips200pro_send_packet((uint8_t)(widgets_id >> 8), IPS200PRO_COMMON_CMD_CREATE,
                                 (uint8_t)widgets_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_init(void)
{
    /* 复位前先把片选与复位释放为高（CubeMX 已配推挽输出，这里保证确定电平） */
    HAL_GPIO_WritePin(IPS200PRO_CS_PORT, IPS200PRO_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(IPS200PRO_RST_PORT, IPS200PRO_RST_PIN, GPIO_PIN_SET);

    ips200pro_page_num = 0U;
    ips200pro_label_num = 0U;
    ips200pro_table_num = 0U;
    ips200pro_meter_num = 0U;
    ips200pro_clock_num = 0U;
    ips200pro_progress_bar_num = 0U;
    ips200pro_waveform_num = 0U;
    ips200pro_image_num = 0U;
    ips200pro_container_num = 0U;

    HAL_GPIO_WritePin(IPS200PRO_RST_PORT, IPS200PRO_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(IPS200PRO_RST_LOW_MS);
    HAL_GPIO_WritePin(IPS200PRO_RST_PORT, IPS200PRO_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(IPS200PRO_RST_HIGH_MS);

    /* 默认参数：UTF-8 源字符串、16 号字（支持中文）、开启优化；CRC 保持关闭 */
    bool ok = ips200pro_set_format(IPS200PRO_FORMAT_UTF8);
    if (ok)
    {
        ok = ips200pro_set_default_font(FONT_SIZE_16);
    }
    if (ok)
    {
        ok = ips200pro_set_optimize(1U);
    }
#if (IPS200PRO_CRC_ENABLE != 0)
    if (ok)
    {
        ok = ips200pro_set_crc_state(1U);
    }
#endif
    return ok;
}

bool ips200pro_set_date(uint16_t year, uint8_t month, uint8_t day)
{
    uint8_t fixed[4] = {0U, 0U, 0U, 0U};
    ips200pro_put_u16_le(&fixed[0], year);
    fixed[2] = month;
    fixed[3] = day;
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_DATE, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_time(uint8_t hour, uint8_t minute, uint8_t second)
{
    uint8_t fixed[4] = {hour, minute, second, 0U};
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_TIME, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_parent(uint16_t child_id, uint16_t parent_id)
{
    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], child_id);
    ips200pro_put_u16_le(&fixed[2], parent_id);
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_PARENT, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_format(ips200pro_format_enum format)
{
    uint8_t fixed[2] = {0U, 0U};
    fixed[0] = (uint8_t)format;
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_FORMAT, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_backlight(uint8_t backlight)
{
    uint8_t fixed[2] = {0U, 0U};
    fixed[0] = backlight;
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_BACKLIGHT, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_direction(ips200pro_display_direction_enum dir)
{
    uint8_t fixed[2] = {0U, 0U};
    fixed[0] = (uint8_t)dir;
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_DIRECTION, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_default_font(ips200pro_font_size_enum font)
{
    uint8_t fixed[2] = {0U, 0U};
    ips200pro_put_u16_le(fixed, (uint16_t)font);
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_FONT_SIZE, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_optimize(uint8_t state)
{
    uint8_t fixed[2] = {0U, 0U};
    fixed[0] = state;
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_OPTIMIZE, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_crc_state(uint8_t crc_state)
{
    uint8_t fixed[2] = {0U, 0U};
    fixed[0] = crc_state;
    return ips200pro_send_packet(IPS200PRO_CMD_PARAMETER_SET, IPS200PRO_SYS_CMD_CRC_STATE, 0U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_delete_widgets(uint16_t widgets_id)
{
    return ips200pro_send_packet((uint8_t)(widgets_id >> 8), IPS200PRO_COMMON_CMD_DELETE,
                                 (uint8_t)widgets_id, NULL, 0U, NULL, 0U);
}

bool ips200pro_set_font(uint16_t widgets_id, ips200pro_font_size_enum font_size)
{
    uint8_t fixed[2] = {0U, 0U};
    ips200pro_put_u16_le(fixed, (uint16_t)font_size);
    return ips200pro_send_packet((uint8_t)(widgets_id >> 8), IPS200PRO_COMMON_CMD_FONT,
                                 (uint8_t)widgets_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_color(uint16_t widgets_id,
                         ips200pro_widgets_color_type_enum color_type,
                         uint16_t color)
{
    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)color_type);
    ips200pro_put_u16_le(&fixed[2], color);
    return ips200pro_send_packet((uint8_t)(widgets_id >> 8), IPS200PRO_COMMON_CMD_COLOR,
                                 (uint8_t)widgets_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_position(uint16_t widgets_id, int16_t x, int16_t y)
{
    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)x);
    ips200pro_put_u16_le(&fixed[2], (uint16_t)y);
    return ips200pro_send_packet((uint8_t)(widgets_id >> 8), IPS200PRO_COMMON_CMD_POSITION,
                                 (uint8_t)widgets_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_set_hidden(uint16_t widgets_id, uint8_t state)
{
    uint8_t fixed[2] = {0U, 0U};
    ips200pro_put_u16_le(fixed, (uint16_t)state);
    return ips200pro_send_packet((uint8_t)(widgets_id >> 8), IPS200PRO_COMMON_CMD_HIDDEN,
                                 (uint8_t)widgets_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

uint16_t ips200pro_page_create(const char *str)
{
    if (ips200pro_page_num >= IPS200PRO_MAX_ID_PAGE)
    {
        return 0U;
    }

    ips200pro_page_num++;
    uint16_t page_id = (uint16_t)((uint16_t)ips200pro_page_num |
                                  ((uint16_t)IPS200PRO_CMD_WIDGET_PAGE << 8));

    if (!ips200pro_create_widgets(page_id, 0, 0, 0U, 0U))
    {
        ips200pro_page_num--;
        return 0U;
    }

    if (str != NULL)
    {
        if (!ips200pro_page_set_title_name(page_id, str))
        {
            return 0U;
        }
        if (!ips200pro_page_switch(page_id, PAGE_ANIM_ON))
        {
            return 0U;
        }
    }
    return page_id;
}

bool ips200pro_page_switch(uint16_t page_id, ips200pro_page_animations_enum anim_en)
{
    uint8_t fixed[2] = {0U, 0U};
    ips200pro_put_u16_le(fixed, (uint16_t)anim_en);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_PAGE, IPS200PRO_PAGE_CMD_SWITCH,
                                 (uint8_t)page_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_page_hidden(uint16_t page_id, uint8_t state)
{
    /* page_id 为 0 时转成全页面 ID（低字节 0），与参考驱动一致 */
    if (page_id == 0U)
    {
        page_id = (uint16_t)((uint16_t)IPS200PRO_CMD_WIDGET_PAGE << 8);
    }
    return ips200pro_set_hidden(page_id, state);
}

bool ips200pro_page_set_title_name(uint16_t page_id, const char *str)
{
    if (str == NULL)
    {
        return false;
    }
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_PAGE, IPS200PRO_COMMON_CMD_VALUE,
                                 (uint8_t)page_id, NULL, 0U,
                                 (const uint8_t *)str, (uint32_t)strlen(str));
}

bool ips200pro_page_set_title_position_width(ips200pro_title_position_enum title_position,
                                             uint8_t title_width)
{
    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)title_position);
    ips200pro_put_u16_le(&fixed[2], (uint16_t)title_width);
    /* 组件 id 固定填 1（参考驱动行为），需在建页前发送生效 */
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_PAGE, IPS200PRO_PAGE_CMD_TITLE, 1U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

uint16_t ips200pro_label_create(int16_t x, int16_t y, uint16_t width, uint16_t height)
{
    if (ips200pro_label_num >= IPS200PRO_MAX_ID_LABEL)
    {
        return 0U;
    }

    ips200pro_label_num++;
    uint16_t label_id = (uint16_t)((uint16_t)ips200pro_label_num |
                                   ((uint16_t)IPS200PRO_CMD_WIDGET_LABEL << 8));

    if (!ips200pro_create_widgets(label_id, x, y, width, height))
    {
        ips200pro_label_num--;
        return 0U;
    }
    return label_id;
}

bool ips200pro_label_printf(uint16_t label_id, const char *format, ...)
{
    if (format == NULL)
    {
        return false;
    }
    va_list args;
    va_start(args, format);
    bool ok = ips200pro_send_formatted(IPS200PRO_CMD_WIDGET_LABEL, IPS200PRO_COMMON_CMD_VALUE,
                                       (uint8_t)label_id, NULL, 0U, format, args);
    va_end(args);
    return ok;
}

bool ips200pro_label_show_string(uint16_t label_id, const char *str)
{
    if (str == NULL)
    {
        return false;
    }
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_LABEL, IPS200PRO_COMMON_CMD_VALUE,
                                 (uint8_t)label_id, NULL, 0U,
                                 (const uint8_t *)str, (uint32_t)strlen(str));
}

bool ips200pro_label_mode(uint16_t label_id, ips200pro_label_mode_enum mode)
{
    uint8_t fixed[2] = {0U, 0U};
    ips200pro_put_u16_le(fixed, (uint16_t)mode);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_LABEL, IPS200PRO_LABEL_CMD_LONG_MODE,
                                 (uint8_t)label_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

uint16_t ips200pro_table_create(int16_t x, int16_t y, uint16_t row_num, uint16_t col_num)
{
    if (ips200pro_table_num >= IPS200PRO_MAX_ID_TABLE)
    {
        return 0U;
    }

    ips200pro_table_num++;
    uint16_t table_id = (uint16_t)((uint16_t)ips200pro_table_num |
                                   ((uint16_t)IPS200PRO_CMD_WIDGET_TABLE << 8));

    if (!ips200pro_create_widgets(table_id, x, y, row_num, col_num))
    {
        ips200pro_table_num--;
        return 0U;
    }
    return table_id;
}

bool ips200pro_table_cell_printf(uint16_t table_id, uint8_t row, uint8_t col,
                                 const char *format, ...)
{
    if (format == NULL)
    {
        return false;
    }

    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)row);
    ips200pro_put_u16_le(&fixed[2], (uint16_t)col);

    va_list args;
    va_start(args, format);
    bool ok = ips200pro_send_formatted(IPS200PRO_CMD_WIDGET_TABLE, IPS200PRO_COMMON_CMD_VALUE,
                                       (uint8_t)table_id, fixed, (uint8_t)sizeof(fixed),
                                       format, args);
    va_end(args);
    return ok;
}

bool ips200pro_table_set_col_width(uint16_t table_id, uint8_t col, uint16_t width)
{
    uint8_t fixed[4];
    /* 参考驱动字段顺序：先列宽、后列号 */
    ips200pro_put_u16_le(&fixed[0], width);
    ips200pro_put_u16_le(&fixed[2], (uint16_t)col);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_TABLE, IPS200PRO_TABLE_CMD_COL_WIDTH,
                                 (uint8_t)table_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_table_select(uint16_t table_id, uint8_t row, uint8_t col)
{
    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)row);
    ips200pro_put_u16_le(&fixed[2], (uint16_t)col);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_TABLE, IPS200PRO_TABLE_CMD_SELECT,
                                 (uint8_t)table_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

uint16_t ips200pro_meter_create(int16_t x, int16_t y, uint16_t size,
                                ips200pro_meter_style_enum style)
{
    if (ips200pro_meter_num >= IPS200PRO_MAX_ID_METER)
    {
        return 0U;
    }

    ips200pro_meter_num++;
    uint16_t meter_id = (uint16_t)((uint16_t)ips200pro_meter_num |
                                   ((uint16_t)IPS200PRO_CMD_WIDGET_METER << 8));

    if (!ips200pro_create_widgets(meter_id, x, y, size, (uint16_t)style))
    {
        ips200pro_meter_num--;
        return 0U;
    }
    return meter_id;
}

bool ips200pro_meter_set_value(uint16_t meter_id, int16_t value)
{
    uint8_t fixed[2];
    ips200pro_put_u16_le(fixed, (uint16_t)value);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_METER, IPS200PRO_COMMON_CMD_VALUE,
                                 (uint8_t)meter_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

uint16_t ips200pro_clock_create(int16_t x, int16_t y, uint16_t clock_size,
                                ips200pro_clock_style_enum clock_type)
{
    if (ips200pro_clock_num >= IPS200PRO_MAX_ID_CLOCK)
    {
        return 0U;
    }

    ips200pro_clock_num++;
    uint16_t clock_id = (uint16_t)((uint16_t)ips200pro_clock_num |
                                   ((uint16_t)IPS200PRO_CMD_WIDGET_CLOCK << 8));

    if (!ips200pro_create_widgets(clock_id, x, y, clock_size, (uint16_t)clock_type))
    {
        ips200pro_clock_num--;
        return 0U;
    }
    return clock_id;
}

uint16_t ips200pro_progress_bar_create(int16_t x, int16_t y, uint16_t width, uint16_t height)
{
    if (ips200pro_progress_bar_num >= IPS200PRO_MAX_ID_PROGRESS_BAR)
    {
        return 0U;
    }

    ips200pro_progress_bar_num++;
    uint16_t progress_bar_id = (uint16_t)((uint16_t)ips200pro_progress_bar_num |
                                          ((uint16_t)IPS200PRO_CMD_WIDGET_BAR << 8));

    if (!ips200pro_create_widgets(progress_bar_id, x, y, width, height))
    {
        ips200pro_progress_bar_num--;
        return 0U;
    }
    return progress_bar_id;
}

bool ips200pro_progress_bar_set_value(uint16_t progress_bar_id,
                                      uint8_t start_value, uint8_t end_value)
{
    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)start_value);
    ips200pro_put_u16_le(&fixed[2], (uint16_t)end_value);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_BAR, IPS200PRO_COMMON_CMD_VALUE,
                                 (uint8_t)progress_bar_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

uint16_t ips200pro_calendar_create(int16_t x, int16_t y, uint16_t width, uint16_t height)
{
    uint16_t calendar_id = (uint16_t)(1U | ((uint16_t)IPS200PRO_CMD_WIDGET_CALENDAR << 8));

    if (!ips200pro_create_widgets(calendar_id, x, y, width, height))
    {
        return 0U;
    }
    return calendar_id;
}

bool ips200pro_calendar_display(uint16_t year, uint8_t month,
                                ips200pro_calendar_mode_enum mode)
{
    uint8_t fixed[4] = {0U, 0U, 0U, 0U};
    ips200pro_put_u16_le(&fixed[0], year);
    fixed[2] = month;
    fixed[3] = (uint8_t)mode;
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_CALENDAR, IPS200PRO_COMMON_CMD_VALUE, 1U,
                                 fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

uint16_t ips200pro_waveform_create(int16_t x, int16_t y, uint16_t width, uint16_t height)
{
    if (ips200pro_waveform_num >= IPS200PRO_MAX_ID_WAVEFORM)
    {
        return 0U;
    }

    ips200pro_waveform_num++;
    uint16_t waveform_id = (uint16_t)((uint16_t)ips200pro_waveform_num |
                                      ((uint16_t)IPS200PRO_CMD_WIDGET_WAVEFORM << 8));

    if (!ips200pro_create_widgets(waveform_id, x, y, width, height))
    {
        ips200pro_waveform_num--;
        return 0U;
    }
    return waveform_id;
}

bool ips200pro_waveform_add_value(uint16_t waveform_id, uint8_t line_id,
                                  const uint16_t *data, uint16_t length, uint16_t color)
{
    if ((data == NULL) || (length == 0U))
    {
        return false;
    }

    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)line_id);
    ips200pro_put_u16_le(&fixed[2], color);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_WAVEFORM, IPS200PRO_COMMON_CMD_VALUE,
                                 (uint8_t)waveform_id, fixed, (uint8_t)sizeof(fixed),
                                 (const uint8_t *)data, (uint32_t)length * 2U);
}

bool ips200pro_waveform_line_state(uint16_t waveform_id, uint16_t line_id, uint16_t line_state)
{
    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], line_id);
    ips200pro_put_u16_le(&fixed[2], line_state);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_WAVEFORM, IPS200PRO_WAVEFORM_CMD_LINE_STATE,
                                 (uint8_t)waveform_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_waveform_line_type(uint16_t waveform_id, uint8_t line_type)
{
    uint8_t fixed[2] = {0U, 0U};
    ips200pro_put_u16_le(fixed, (uint16_t)line_type);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_WAVEFORM, IPS200PRO_WAVEFORM_CMD_LINE_TYPE,
                                 (uint8_t)waveform_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

bool ips200pro_waveform_clear(uint16_t waveform_id)
{
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_WAVEFORM, IPS200PRO_WAVEFORM_CMD_CLEAR,
                                 (uint8_t)waveform_id, NULL, 0U, NULL, 0U);
}

uint16_t ips200pro_image_create(int16_t x, int16_t y, uint16_t width, uint16_t height)
{
    if (ips200pro_image_num >= IPS200PRO_MAX_ID_IMAGE)
    {
        return 0U;
    }

    ips200pro_image_num++;
    uint16_t image_id = (uint16_t)((uint16_t)ips200pro_image_num |
                                   ((uint16_t)IPS200PRO_CMD_WIDGET_IMAGE << 8));

    if (!ips200pro_create_widgets(image_id, x, y, width, height))
    {
        ips200pro_image_num--;
        return 0U;
    }
    return image_id;
}

bool ips200pro_image_display(uint16_t image_id, const void *image,
                             uint16_t width, uint16_t height,
                             ips200pro_image_type_enum image_type, uint8_t threshold)
{
    bool no_image = (image == NULL) || (width == 0U) || (height == 0U) ||
                    (image_type == IMAGE_NULL);
    uint16_t send_width = 0U;
    uint16_t send_height = 0U;
    uint8_t send_type = (uint8_t)IMAGE_NULL;
    uint32_t image_size = 0U;
    const uint8_t *image_data = (const uint8_t *)image;

    if (!no_image)
    {
        send_width = width;
        send_height = height;
        send_type = (uint8_t)image_type;
        uint32_t bytes_per_pixel;

        if (image_type == IMAGE_RGB565)
        {
            bytes_per_pixel = 2U;
        }
        else
        {
            bytes_per_pixel = 1U;
        }
        image_size = (uint32_t)width * (uint32_t)height * bytes_per_pixel;
    }

    /* 定长 8 字节：宽、高、分片起始标志、图像类型、二值化阈值 */
    uint8_t fixed[8] = {0U};
    ips200pro_put_u16_le(&fixed[0], send_width);
    ips200pro_put_u16_le(&fixed[2], send_height);
    fixed[4] = 1U;
    fixed[5] = send_type;
    ips200pro_put_u16_le(&fixed[6], (uint16_t)threshold);

    uint32_t max_chunk = IPS200PRO_PACKET_MAX_BYTES - IPS200PRO_HEADER_BYTES -
                         (uint32_t)sizeof(fixed);
    do
    {
        uint32_t chunk;

        if (image_size > max_chunk)
        {
            chunk = max_chunk;
        }
        else
        {
            chunk = image_size;
        }
        if (!ips200pro_send_packet(IPS200PRO_CMD_WIDGET_IMAGE, IPS200PRO_COMMON_CMD_VALUE,
                                   (uint8_t)image_id, fixed, (uint8_t)sizeof(fixed),
                                   image_data, chunk))
        {
            return false;
        }
        if (chunk > 0U)
        {
            image_data += chunk;
            image_size -= chunk;
        }
        fixed[4] = 0U; /* 后续分片起始标志清零 */
    } while (image_size > 0U);

    return true;
}

bool ips200pro_image_draw_line(uint16_t image_id, uint8_t line_id, const void *line_data,
                               uint16_t line_length, ips200pro_image_line_type_enum data_type,
                               uint16_t color)
{
    if ((line_id == 0U) || (line_id > IPS200PRO_MAX_ID_IMAGE_LINE))
    {
        return false;
    }

    /* 定长 4 字节：线号、坐标类型、颜色 */
    uint8_t fixed[4] = {0U, 0U, 0U, 0U};
    fixed[0] = line_id;
    fixed[1] = (uint8_t)data_type;
    ips200pro_put_u16_le(&fixed[2], color);

    /* UINT8 每个点 2 字节（x,y 各 1 字节），UINT16 每个点 4 字节 */
    uint32_t payload_len = (uint32_t)data_type * (uint32_t)line_length * 2U;
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_IMAGE, IPS200PRO_IMAGE_CMD_DRAW_LINE,
                                 (uint8_t)image_id, fixed, (uint8_t)sizeof(fixed),
                                 (const uint8_t *)line_data, payload_len);
}

bool ips200pro_image_draw_rectangle(uint16_t image_id, uint8_t rectangle_id,
                                    int16_t x, int16_t y,
                                    uint16_t rectangle_width, uint16_t rectangle_height,
                                    uint16_t color)
{
    if ((rectangle_id == 0U) || (rectangle_id > IPS200PRO_MAX_ID_IMAGE_RECTANGLE))
    {
        return false;
    }

    /* 定长 12 字节：框号、x、y、宽、高、颜色 */
    uint8_t fixed[12];
    ips200pro_put_u16_le(&fixed[0], (uint16_t)rectangle_id);
    ips200pro_put_u16_le(&fixed[2], (uint16_t)x);
    ips200pro_put_u16_le(&fixed[4], (uint16_t)y);
    ips200pro_put_u16_le(&fixed[6], rectangle_width);
    ips200pro_put_u16_le(&fixed[8], rectangle_height);
    ips200pro_put_u16_le(&fixed[10], color);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_IMAGE, IPS200PRO_IMAGE_CMD_DRAW_RECTANGLE,
                                 (uint8_t)image_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}

uint16_t ips200pro_container_create(int16_t x, int16_t y, uint16_t width, uint16_t height)
{
    if (ips200pro_container_num >= IPS200PRO_MAX_ID_CONTAINER)
    {
        return 0U;
    }

    ips200pro_container_num++;
    uint16_t container_id = (uint16_t)((uint16_t)ips200pro_container_num |
                                       ((uint16_t)IPS200PRO_CMD_WIDGET_CONTAINER << 8));

    if (!ips200pro_create_widgets(container_id, x, y, width, height))
    {
        ips200pro_container_num--;
        return 0U;
    }
    return container_id;
}

bool ips200pro_container_radius(uint16_t container_id, uint16_t border_width, uint16_t radius)
{
    uint8_t fixed[4];
    ips200pro_put_u16_le(&fixed[0], border_width);
    ips200pro_put_u16_le(&fixed[2], radius);
    return ips200pro_send_packet(IPS200PRO_CMD_WIDGET_CONTAINER, IPS200PRO_COMMON_CMD_VALUE,
                                 (uint8_t)container_id, fixed, (uint8_t)sizeof(fixed), NULL, 0U);
}
