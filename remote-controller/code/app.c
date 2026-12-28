/**
  * @file    app.c
  * @brief   遥控器应用层：主循环时间片调度、多层菜单（模式选择/速度上限）、驾驶界面、
  *          急停/失联/ARM 状态机、左右轮目标合成、50 Hz 上行控制帧与下行遥测解析、OLED 渲染
  * @author  sdadz-luo
  */

#include "headline.h"

/* 主循环时间片（HAL_GetTick 1 ms 节拍，无外设中断） */
#define APP_TICK_INPUT_MS 10U  /* 按键、摇杆、状态机、OLED 单页刷新 */
#define APP_TICK_TX_MS    20U  /* 控制帧发送 + ACK 遥测读取（50 Hz） */
#define APP_TICK_UI_MS    100U /* 显示内容重建（10 Hz） */

/* 速度上限（mm/s）：默认 500、步进 50、限幅 0–1800 */
#define APP_VMAX_DEFAULT_MM_S 500U
#define APP_VMAX_STEP_MM_S    50U
#define APP_VMAX_MIN_MM_S     0U
#define APP_VMAX_MAX_MM_S     1800U

/* 超时与重试：ACK 链路 500 ms、遥测新鲜度 500 ms、外设初始化失败重试 1000 ms */
#define APP_LINK_TIMEOUT_MS      500U
#define APP_TELEMETRY_TIMEOUT_MS 500U
#define APP_RETRY_PERIOD_MS      1000U

/* 模式切换请求：重复发送至多 1.5 s，失败提示显示 2 s */
#define APP_MODE_REQ_TIMEOUT_MS 1500U
#define APP_SWITCH_FAILED_MS    2000U

/* OLED 布局：5 行 × 12 px 字高，行起点 y = 0/13/26/39/52；行缓冲 32 字节（最长行 22 字节） */
#define APP_UI_LINE_STEP 13U
#define APP_UI_LINE_SIZE 32U

/* 菜单各页条目数 */
#define APP_MENU_MAIN_COUNT  3U /* 模式选择 / 速度上限 / 返回驾驶 */
#define APP_MENU_MODE_COUNT  4U /* 遥控模式 / 定距跟随 / 退出回菜单 / 返回 */
#define APP_MENU_LIMIT_COUNT 2U /* 速度上限值（确认进入编辑） / 返回 */

/* 界面页面：驾驶界面 + 多层菜单（主菜单 → 模式选择 / 速度上限） */
typedef enum
{
    APP_PAGE_DRIVE = 0,  /* 驾驶界面（5 行状态显示） */
    APP_PAGE_MENU_MAIN,  /* 主菜单 */
    APP_PAGE_MENU_MODE,  /* 模式选择子页（仅遥控模式 / 定距跟随） */
    APP_PAGE_MENU_LIMIT  /* 速度上限子页（行内编辑，步进 50 mm/s） */
} AppUiPage;

static uint16_t s_vmax_mm_s;        /* 速度上限（mm/s） */
static bool s_armed;                /* 行驶使能：摇杆回中置位；急停/上电未回中为假 */
static bool s_estop;                /* 急停锁存：K12 切换，解除要求摇杆回中 */
static bool s_link_ok;              /* 500 ms 内收到过硬件 ACK */
static bool s_telemetry_seen;       /* 上电以来是否收到过合法遥测帧 */
static bool s_telemetry_fresh;      /* 500 ms 内收到过合法遥测帧 */
static bool s_oled_ready;           /* OLED 已初始化成功 */
static uint32_t s_last_ack_ms;      /* 最近一次收到硬件 ACK 的时刻 */
static uint32_t s_last_telemetry_ms;/* 最近一次收到合法遥测帧的时刻 */
static uint32_t s_last_oled_retry_ms;
static uint32_t s_last_nrf_retry_ms;
static uint32_t s_last_input_ms;
static uint32_t s_last_tx_ms;
static uint32_t s_last_ui_ms;
static int16_t s_left_target_mm_s;  /* 发送目标：左侧两轮（mm/s），失联/急停/未 ARM/菜单中清零 */
static int16_t s_right_target_mm_s; /* 发送目标：右侧两轮（mm/s） */
static int16_t s_ui_left_mm_s;      /* 显示目标：左侧两轮（mm/s），不受链路状态影响 */
static int16_t s_ui_right_mm_s;     /* 显示目标：右侧两轮（mm/s） */
static uint8_t s_tx_seq;            /* 上行帧序号（每帧 +1，0–255 回绕） */
static uint8_t s_oled_send_page;    /* 下一待发送的 OLED 页号 */
static ProtoTelemetry s_telemetry;  /* 最近一帧合法遥测 */

/* 多层菜单与模式请求状态 */
static AppUiPage s_ui_page;         /* 当前界面页面 */
static uint8_t s_menu_cursor;       /* 当前页面菜单光标行号 */
static bool s_menu_edit;            /* 速度上限子页行内编辑态 */
static uint8_t s_mode_req;          /* 正在发送的 mode_req（0=无请求） */
static uint8_t s_mode_req_target_mode; /* 期望车端遥测回报的模式（PROTO_MODE_*） */
static uint32_t s_mode_req_start_ms;/* 请求开始时刻 */
static bool s_switch_failed;        /* 模式请求超时失败提示 */
static uint32_t s_switch_failed_ms; /* 失败提示开始时刻 */

/* 有界格式化：错误或截断（超出 size）时把 buf 置空串，避免显示半截内容 */
static void app_format(char *buf, size_t size, const char *fmt, ...)
{
    va_list args;
    int n;

    if ((buf == NULL) || (size == 0U)) return;

    va_start(args, fmt);
    n = vsnprintf(buf, size, fmt, args);
    va_end(args);
    if ((n < 0) || ((size_t)n >= size))
    {
        buf[0] = '\0';
    }
}

/* mm/s 整数 → m/s 两位小数文本（0.01 m/s 四舍五入）；with_sign 为真时正数带 '+' */
static void app_format_mm_s(char *buf, size_t size, int16_t speed_mm_s, bool with_sign)
{
    uint32_t magnitude;
    uint32_t centi;
    unsigned long whole;
    unsigned long frac;

    if (speed_mm_s < 0)
    {
        magnitude = (uint32_t)(-(int32_t)speed_mm_s);
    }
    else
    {
        magnitude = (uint32_t)speed_mm_s;
    }
    centi = (magnitude + 5U) / 10U; /* 单位 0.01 m/s：1 mm/s = 0.1 centi */
    whole = (unsigned long)(centi / 100U);
    frac = (unsigned long)(centi % 100U);

    if (speed_mm_s < 0)
    {
        app_format(buf, size, "-%lu.%02lu", whole, frac);
    }
    else if (with_sign)
    {
        app_format(buf, size, "+%lu.%02lu", whole, frac);
    }
    else
    {
        app_format(buf, size, "%lu.%02lu", whole, frac);
    }
}

/* 速度 float m/s → 两位小数文本（0.01 m/s 四舍五入）；with_sign 为真时正数带 '+' */
static void app_format_mps(char *buf, size_t size, float speed_mps, bool with_sign)
{
    float scaled = speed_mps * 100.0f;
    bool negative = false;
    uint32_t centi;
    unsigned long whole;
    unsigned long frac;

    if (scaled < 0.0f)
    {
        negative = true;
        scaled = -scaled;
    }
    /* 限幅防 float→uint32 越界（仅显示用，正常车速远小于该值） */
    if (scaled > 3000000.0f) scaled = 3000000.0f;
    centi = (uint32_t)(scaled + 0.5f);
    whole = (unsigned long)(centi / 100U);
    frac = (unsigned long)(centi % 100U);

    if (negative)
    {
        app_format(buf, size, "-%lu.%02lu", whole, frac);
    }
    else if (with_sign)
    {
        app_format(buf, size, "+%lu.%02lu", whole, frac);
    }
    else
    {
        app_format(buf, size, "%lu.%02lu", whole, frac);
    }
}

/* 速度上限 → "0.50 m/s" 文本 */
static void app_format_vmax(char *buf, size_t size)
{
    uint32_t limit_centi = ((uint32_t)s_vmax_mm_s + 5U) / 10U;
    unsigned long whole = (unsigned long)(limit_centi / 100U);
    unsigned long frac = (unsigned long)(limit_centi % 100U);

    app_format(buf, size, "%lu.%02lu m/s", whole, frac);
}

/* 比例（±1 已限幅）× 速度上限 → mm/s，四舍五入（绝对值 ≥0.5 进位） */
static int16_t app_ratio_to_mm_s(float ratio, uint16_t vmax_mm_s)
{
    float value = ratio * (float)vmax_mm_s;

    if (ratio >= 0.0f)
    {
        value += 0.5f;
    }
    else
    {
        value -= 0.5f;
    }
    return (int16_t)value;
}

/* 速度上限加/减一步（50 mm/s，限幅 0–1800） */
static void app_adjust_vmax(bool increase)
{
    if (increase)
    {
        if ((uint16_t)(s_vmax_mm_s + APP_VMAX_STEP_MM_S) > APP_VMAX_MAX_MM_S)
        {
            s_vmax_mm_s = APP_VMAX_MAX_MM_S;
        }
        else
        {
            s_vmax_mm_s = (uint16_t)(s_vmax_mm_s + APP_VMAX_STEP_MM_S);
        }
    }
    else
    {
        if (s_vmax_mm_s < (uint16_t)(APP_VMAX_MIN_MM_S + APP_VMAX_STEP_MM_S))
        {
            s_vmax_mm_s = APP_VMAX_MIN_MM_S;
        }
        else
        {
            s_vmax_mm_s = (uint16_t)(s_vmax_mm_s - APP_VMAX_STEP_MM_S);
        }
    }
}

/* 发起模式切换请求：回驾驶界面并持续发送 mode_req 直到遥测回报目标模式或超时 */
static void app_request_mode(uint8_t mode_req, uint8_t target_mode)
{
    s_mode_req = mode_req;
    s_mode_req_target_mode = target_mode;
    s_mode_req_start_ms = HAL_GetTick();
    s_switch_failed = false;
    s_armed = false; /* 切换期间发送目标为 0，摇杆回中后重新使能 */
    s_ui_page = APP_PAGE_DRIVE;
    s_menu_cursor = 0U;
    s_menu_edit = false;
}

static void app_menu_enter(void)
{
    s_ui_page = APP_PAGE_MENU_MAIN;
    s_menu_cursor = 0U;
    s_menu_edit = false;
    s_armed = false; /* 菜单期间不输出驾驶目标，退出后摇杆回中重新使能 */
}

static void app_menu_leave(void)
{
    s_ui_page = APP_PAGE_DRIVE;
    s_menu_cursor = 0U;
    s_menu_edit = false;
}

/* 菜单页面内光标上/下移动（循环） */
static void app_menu_move(int8_t delta, uint8_t count)
{
    if (delta < 0)
    {
        if (s_menu_cursor == 0U)
        {
            s_menu_cursor = (uint8_t)(count - 1U);
        }
        else
        {
            s_menu_cursor--;
        }
    }
    else
    {
        s_menu_cursor++;
        if (s_menu_cursor >= count) s_menu_cursor = 0U;
    }
}

/* 处理本拍新按下边沿：K5/K6 调速上限；K12 急停锁存/解除；K11 开关菜单；
   菜单内 K1 上 / K2 下 / K3 确认 / K4 返回（速度上限子页编辑态 K1 加 / K2 减 / K3 或 K4 完成） */
static void app_handle_keys(uint16_t pressed)
{
    if ((pressed & KEY_BIT_K5) != 0U) app_adjust_vmax(true);
    if ((pressed & KEY_BIT_K6) != 0U) app_adjust_vmax(false);

    if ((pressed & KEY_BIT_K12) != 0U)
    {
        if (s_estop)
        {
            /* 解除急停要求两摇杆回中；条件不满足保持急停 */
            if (joystick_get()->centered)
            {
                s_estop = false;
                s_armed = true;
            }
        }
        else
        {
            s_estop = true;
            s_armed = false;
        }
        app_menu_leave(); /* 急停后回驾驶界面显示状态 */
    }

    if (s_ui_page == APP_PAGE_DRIVE)
    {
        if ((pressed & KEY_BIT_K11) != 0U) app_menu_enter();
        return;
    }

    /* 菜单中 K11 关闭菜单并回驾驶界面 */
    if ((pressed & KEY_BIT_K11) != 0U)
    {
        app_menu_leave();
        return;
    }

    if (s_menu_edit)
    {
        if ((pressed & KEY_BIT_K1) != 0U) app_adjust_vmax(true);
        else if ((pressed & KEY_BIT_K2) != 0U) app_adjust_vmax(false);
        else if (((pressed & KEY_BIT_K3) != 0U) || ((pressed & KEY_BIT_K4) != 0U)) s_menu_edit = false;
        return;
    }

    if (s_ui_page == APP_PAGE_MENU_MAIN)
    {
        if ((pressed & KEY_BIT_K1) != 0U) app_menu_move(-1, APP_MENU_MAIN_COUNT);
        else if ((pressed & KEY_BIT_K2) != 0U) app_menu_move(1, APP_MENU_MAIN_COUNT);
        else if ((pressed & KEY_BIT_K4) != 0U) app_menu_leave();
        else if ((pressed & KEY_BIT_K3) != 0U)
        {
            if (s_menu_cursor == 0U)
            {
                s_ui_page = APP_PAGE_MENU_MODE;
                s_menu_cursor = 0U;
            }
            else if (s_menu_cursor == 1U)
            {
                s_ui_page = APP_PAGE_MENU_LIMIT;
                s_menu_cursor = 0U;
            }
            else
            {
                app_menu_leave();
            }
        }
    }
    else if (s_ui_page == APP_PAGE_MENU_MODE)
    {
        if ((pressed & KEY_BIT_K1) != 0U) app_menu_move(-1, APP_MENU_MODE_COUNT);
        else if ((pressed & KEY_BIT_K2) != 0U) app_menu_move(1, APP_MENU_MODE_COUNT);
        else if ((pressed & KEY_BIT_K4) != 0U)
        {
            s_ui_page = APP_PAGE_MENU_MAIN;
            s_menu_cursor = 1U;
        }
        else if ((pressed & KEY_BIT_K3) != 0U)
        {
            if (s_menu_cursor == 0U)
            {
                app_request_mode(PROTO_MODE_REQ_REMOTE, PROTO_MODE_REMOTE);
            }
            else if (s_menu_cursor == 1U)
            {
                app_request_mode(PROTO_MODE_REQ_HOLD, PROTO_MODE_HOLD);
            }
            else if (s_menu_cursor == 2U)
            {
                /* 请求车端退出演示回菜单（车端遥测 mode 回报 IDLE 即完成） */
                app_request_mode(PROTO_MODE_REQ_EXIT, PROTO_MODE_IDLE);
            }
            else
            {
                s_ui_page = APP_PAGE_MENU_MAIN;
                s_menu_cursor = 1U;
            }
        }
    }
    else if (s_ui_page == APP_PAGE_MENU_LIMIT)
    {
        if ((pressed & KEY_BIT_K1) != 0U) app_menu_move(-1, APP_MENU_LIMIT_COUNT);
        else if ((pressed & KEY_BIT_K2) != 0U) app_menu_move(1, APP_MENU_LIMIT_COUNT);
        else if ((pressed & KEY_BIT_K4) != 0U)
        {
            s_ui_page = APP_PAGE_MENU_MAIN;
            s_menu_cursor = 1U;
        }
        else if ((pressed & KEY_BIT_K3) != 0U)
        {
            if (s_menu_cursor == 0U)
            {
                s_menu_edit = true;
            }
            else
            {
                s_ui_page = APP_PAGE_MENU_MAIN;
                s_menu_cursor = 1U;
            }
        }
    }
}

/* 每 10 ms 更新链路/遥测超时、回中自动使能、模式请求超时与失败提示计时 */
static void app_update_state(uint32_t now)
{
    s_link_ok = ((uint32_t)(now - s_last_ack_ms) <= APP_LINK_TIMEOUT_MS);
    s_telemetry_fresh = s_telemetry_seen
                        && ((uint32_t)(now - s_last_telemetry_ms) <= APP_TELEMETRY_TIMEOUT_MS);

    /* 仅驾驶界面且无模式切换请求时允许回中自动使能（菜单/切换期间保持未使能，退出后须回中） */
    if (!s_estop && !s_armed && (s_ui_page == APP_PAGE_DRIVE) && (s_mode_req == 0U) &&
        joystick_get()->centered)
    {
        s_armed = true; /* 上电、退出急停/菜单或模式切换后：摇杆回中自动使能 */
    }

    if ((s_mode_req != 0U) &&
        ((uint32_t)(now - s_mode_req_start_ms) >= APP_MODE_REQ_TIMEOUT_MS))
    {
        s_mode_req = 0U;
        s_switch_failed = true;
        s_switch_failed_ms = now;
    }
    if (s_switch_failed &&
        ((uint32_t)(now - s_switch_failed_ms) >= APP_SWITCH_FAILED_MS))
    {
        s_switch_failed = false;
    }
}

/* 左摇杆混控（x=右正、y=前正，归一化 ±1）：
   1) 圆形限幅：sqrt(x²+y²)>1 时同步缩小，任意方向推满幅度一致；
   2) 斜向推动 = 前进中转向：外侧轮保持油门 y，内侧轮乘 (1-|x|) 线性减速（不反转）；
   3) 横向分量超过纵向分量时，差值转成原地转（spin），纯左右推仍可原地转 */
static void app_mix_left_stick(float x, float y, float *out_left, float *out_right)
{
    float len = sqrtf(x * x + y * y);
    float lateral;
    float spin;
    float outer;
    float inner;

    if (len > 1.0f)
    {
        x /= len;
        y /= len;
    }

    lateral = fabsf(x);
    spin = lateral - fabsf(y);
    if (spin < 0.0f) spin = 0.0f;

    outer = y;
    inner = y * (1.0f - lateral);
    if (x >= 0.0f)
    {
        /* 右转：左轮外侧（保持油门）、右轮内侧（减速） */
        *out_left = outer + spin;
        *out_right = inner - spin;
    }
    else
    {
        /* 左转：右轮外侧、左轮内侧 */
        *out_left = inner - spin;
        *out_right = outer + spin;
    }
}

/* 左右轮目标合成：先按摇杆与速度上限算出本地目标（OLED 显示用，失联不影响）；
   发送目标再加安全门：ARM、非急停、链路正常、驾驶界面且无切换请求，否则强制 0 */
static void app_update_targets(void)
{
    const JoystickState *joy = joystick_get();
    float mix_left;
    float mix_right;
    int16_t left_local;
    int16_t right_local;

    app_mix_left_stick(joy->lh, joy->lv, &mix_left, &mix_right);

    /* 右摇杆 X：原地自转叠加（正=右转），叠加后限幅 ±1 */
    mix_left += joy->rh;
    mix_right -= joy->rh;
    if (mix_left > 1.0f) mix_left = 1.0f;
    if (mix_left < -1.0f) mix_left = -1.0f;
    if (mix_right > 1.0f) mix_right = 1.0f;
    if (mix_right < -1.0f) mix_right = -1.0f;

    if (!s_armed || s_estop)
    {
        left_local = 0;
        right_local = 0;
    }
    else
    {
        left_local = app_ratio_to_mm_s(mix_left, s_vmax_mm_s);
        right_local = app_ratio_to_mm_s(mix_right, s_vmax_mm_s);
    }
    s_ui_left_mm_s = left_local;
    s_ui_right_mm_s = right_local;

    if (!s_armed || s_estop || !s_link_ok ||
        (s_ui_page != APP_PAGE_DRIVE) || (s_mode_req != 0U))
    {
        s_left_target_mm_s = 0;
        s_right_target_mm_s = 0;
        return;
    }
    s_left_target_mm_s = left_local;
    s_right_target_mm_s = right_local;
}

/* 20 ms 节拍：组装并发送 32 字节控制帧（含 mode_req），读取 ACK 与遥测载荷 */
static void app_tx_step(uint32_t now)
{
    ProtoControl control = {0};
    uint8_t frame[PROTO_FRAME_SIZE];
    Nrf24TxResult result = {0};

    control.flags = 0U;
    if (s_armed) control.flags |= PROTO_FLAG_ARM;
    if (s_estop) control.flags |= PROTO_FLAG_ESTOP;
    control.speed_limit_mm_s = s_vmax_mm_s;
    control.left_target_mm_s = s_left_target_mm_s;
    control.right_target_mm_s = s_right_target_mm_s;
    control.mode_req = s_mode_req;

    proto_encode_control(frame, s_tx_seq, &control);
    s_tx_seq++;

    if (!nrf24_send(frame, &result)) return;

    if (result.acked)
    {
        s_last_ack_ms = now;
        s_link_ok = true;
    }
    else
    {
        return; /* MAX_RT/超时：无有效 ACK，不解析载荷 */
    }

    if (result.has_ack_payload)
    {
        ProtoTelemetry telemetry;

        if (proto_parse_telemetry(result.ack_payload, &telemetry))
        {
            s_telemetry = telemetry;
            s_last_telemetry_ms = now;
            s_telemetry_seen = true;
            s_telemetry_fresh = true;

            /* 车端已回报期望的模式：请求完成 */
            if ((s_mode_req != 0U) && (telemetry.mode == s_mode_req_target_mode))
            {
                s_mode_req = 0U;
            }
        }
    }
}

/* 车端当前模式中文名（遥测不新鲜显示 "--"） */
static const char *app_car_mode_name(void)
{
    if (!s_telemetry_fresh) return "--";

    switch (s_telemetry.mode)
    {
        case PROTO_MODE_IDLE: return "菜单";
        case PROTO_MODE_TRACK: return "循迹";
        case PROTO_MODE_REMOTE: return "遥控";
        case PROTO_MODE_HOLD: return "定距跟随";
        default: return "--";
    }
}

/* 状态行文本：本地急停 > 失联 > 摇杆回中 > 正常 */
static const char *app_status_text(void)
{
    if (s_estop) return "急停";
    if (!s_link_ok) return "失联";
    if (!s_armed) return "摇杆回中";
    return "正常";
}

/* 菜单条目行：前缀（光标/编辑）+ 文本，绘制在标题下方第 row 行 */
static void app_menu_draw_item(uint8_t row, const char *text)
{
    char line[APP_UI_LINE_SIZE];
    const char *prefix = "   ";

    if (row == s_menu_cursor)
    {
        prefix = ">  ";
        if ((row == 0U) && s_menu_edit) prefix = ">> ";
    }
    app_format(line, sizeof(line), "%s%s", prefix, text);
    oled_draw_text(0U, (uint8_t)((uint8_t)(1U + row) * APP_UI_LINE_STEP), line);
}

/* 绘制多层菜单当前页 */
static void app_render_menu(void)
{
    char value[24];

    oled_clear();

    if (s_ui_page == APP_PAGE_MENU_MAIN)
    {
        oled_draw_text(0U, 0U, "主菜单");
        app_menu_draw_item(0U, "模式选择");
        app_menu_draw_item(1U, "速度上限");
        app_menu_draw_item(2U, "返回驾驶");
    }
    else if (s_ui_page == APP_PAGE_MENU_MODE)
    {
        oled_draw_text(0U, 0U, "模式选择");
        app_menu_draw_item(0U, "遥控模式");
        app_menu_draw_item(1U, "定距跟随");
        app_menu_draw_item(2U, "退出回菜单");
        app_menu_draw_item(3U, "返回");
    }
    else if (s_ui_page == APP_PAGE_MENU_LIMIT)
    {
        oled_draw_text(0U, 0U, "速度上限");
        app_format_vmax(value, sizeof(value));
        app_menu_draw_item(0U, value);
        app_menu_draw_item(1U, "返回");
        if (s_menu_edit)
        {
            oled_draw_text(0U, (uint8_t)(4U * APP_UI_LINE_STEP), "K1+ K2- K3:OK");
        }
        else
        {
            oled_draw_text(0U, (uint8_t)(4U * APP_UI_LINE_STEP), "K3:EDIT K5+ K6-");
        }
    }
}

/* 100 ms 节拍：重建 5 行显示帧缓冲（实际发送由 10 ms 节拍逐页完成） */
static void app_ui_render(void)
{
    char line[APP_UI_LINE_SIZE];
    char left_str[12];
    char right_str[12];
    char speed_str[16];
    uint32_t now = HAL_GetTick();

    if (s_ui_page != APP_PAGE_DRIVE)
    {
        app_render_menu();
        return;
    }

    oled_clear();

    /* 行 0（y=0）：车端模式 + 本地状态；切换提示临时覆盖；优先级 急停 > 失联 > 提示 > 正常状态 */
    if (s_estop)
    {
        app_format(line, sizeof(line), "%s 急停", app_car_mode_name());
    }
    else if (!s_link_ok)
    {
        app_format(line, sizeof(line), "%s 失联", app_car_mode_name());
    }
    else if (s_mode_req != 0U)
    {
        app_format(line, sizeof(line), "切换中");
    }
    else if (s_switch_failed &&
             ((uint32_t)(now - s_switch_failed_ms) < APP_SWITCH_FAILED_MS))
    {
        app_format(line, sizeof(line), "切换失败");
    }
    else
    {
        app_format(line, sizeof(line), "%s %s", app_car_mode_name(), app_status_text());
    }
    oled_draw_text(0U, 0U, line);

    /* 行 1（y=13）：速度上限 */
    app_format_vmax(speed_str, sizeof(speed_str));
    app_format(line, sizeof(line), "上限 %s", speed_str);
    oled_draw_text(0U, (uint8_t)(1U * APP_UI_LINE_STEP), line);

    /* 行 2（y=26）：本地目标速度（仅车端处于遥控模式时显示，其余显示 --） */
    if (s_telemetry_fresh && (s_telemetry.mode == PROTO_MODE_REMOTE))
    {
        app_format_mm_s(left_str, sizeof(left_str), s_ui_left_mm_s, true);
        app_format_mm_s(right_str, sizeof(right_str), s_ui_right_mm_s, true);
        app_format(line, sizeof(line), "目标 L%s R%s", left_str, right_str);
    }
    else
    {
        app_format(line, sizeof(line), "目标 --");
    }
    oled_draw_text(0U, (uint8_t)(2U * APP_UI_LINE_STEP), line);

    /* 行 3（y=39）：车端实测平均速度（遥测新鲜才显示，否则 --） */
    if (s_telemetry_fresh)
    {
        app_format_mps(left_str, sizeof(left_str), s_telemetry.speed_mps, false);
        app_format(line, sizeof(line), "实际 %s m/s", left_str);
    }
    else
    {
        app_format(line, sizeof(line), "实际 --");
    }
    oled_draw_text(0U, (uint8_t)(3U * APP_UI_LINE_STEP), line);

    /* 行 4（y=52）：ToF 最近有效距离（无效/未就绪显示 ToF ---） */
    if (s_telemetry_fresh && ((s_telemetry.status & PROTO_STATUS_TOF_VALID) != 0U)
        && (s_telemetry.tof_distance_mm != PROTO_TOF_INVALID_MM))
    {
        app_format(line, sizeof(line), "ToF %u mm", (unsigned int)s_telemetry.tof_distance_mm);
    }
    else
    {
        app_format(line, sizeof(line), "ToF ---");
    }
    oled_draw_text(0U, (uint8_t)(4U * APP_UI_LINE_STEP), line);
}

void app_init(void)
{
    uint32_t now;

    s_vmax_mm_s = APP_VMAX_DEFAULT_MM_S;
    s_armed = false;
    s_estop = false;
    s_link_ok = true; /* 上电 500 ms 内未见 ACK 前暂不判失联 */
    s_telemetry_seen = false;
    s_telemetry_fresh = false;
    s_left_target_mm_s = 0;
    s_right_target_mm_s = 0;
    s_ui_left_mm_s = 0;
    s_ui_right_mm_s = 0;
    s_tx_seq = 0U;
    s_oled_send_page = 0U;
    s_oled_ready = false;
    s_ui_page = APP_PAGE_DRIVE;
    s_menu_cursor = 0U;
    s_menu_edit = false;
    s_mode_req = 0U;
    s_mode_req_target_mode = PROTO_MODE_IDLE;
    s_mode_req_start_ms = 0U;
    s_switch_failed = false;
    s_switch_failed_ms = 0U;
    memset(&s_telemetry, 0, sizeof(s_telemetry));

    key_init();
    joystick_init(); /* ADC 校准 + DMA 连续采样 */

    s_oled_ready = oled_init();
    (void)nrf24_init(); /* 失败不阻塞，主循环每 1 s 重试 */

    now = HAL_GetTick();
    s_last_ack_ms = now;
    s_last_telemetry_ms = now;
    s_last_oled_retry_ms = now;
    s_last_nrf_retry_ms = now;
    s_last_input_ms = now;
    s_last_tx_ms = now;
    s_last_ui_ms = now;
}

void app_main(void)
{
    uint32_t now = HAL_GetTick();

    /* 10 ms：输入采集 → 菜单/按键 → 状态机 → 目标 → 外设重试 → OLED 刷新一页 */
    if ((uint32_t)(now - s_last_input_ms) >= APP_TICK_INPUT_MS)
    {
        s_last_input_ms = now;

        key_poll();
        joystick_update();
        app_handle_keys(key_take_pressed());
        app_update_state(now);
        app_update_targets();

        if (!nrf24_is_ready()
            && ((uint32_t)(now - s_last_nrf_retry_ms) >= APP_RETRY_PERIOD_MS))
        {
            s_last_nrf_retry_ms = now;
            (void)nrf24_init();
        }
        if (!s_oled_ready
            && ((uint32_t)(now - s_last_oled_retry_ms) >= APP_RETRY_PERIOD_MS))
        {
            s_last_oled_retry_ms = now;
            s_oled_ready = oled_init();
        }

        if (s_oled_ready)
        {
            (void)oled_send_page(s_oled_send_page);
            s_oled_send_page++;
            if (s_oled_send_page >= OLED_PAGE_COUNT) s_oled_send_page = 0U;
        }
    }

    /* 20 ms：控制帧发送 + ACK 遥测（50 Hz） */
    now = HAL_GetTick();
    if ((uint32_t)(now - s_last_tx_ms) >= APP_TICK_TX_MS)
    {
        s_last_tx_ms = now;
        app_tx_step(now);
    }

    /* 100 ms：重建显示内容（10 Hz） */
    now = HAL_GetTick();
    if ((uint32_t)(now - s_last_ui_ms) >= APP_TICK_UI_MS)
    {
        s_last_ui_ms = now;
        if (s_oled_ready)
        {
            app_ui_render();
        }
    }
}
