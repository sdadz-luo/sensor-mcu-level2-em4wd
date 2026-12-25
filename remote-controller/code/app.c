/**
  * @file    app.c
  * @brief   遥控器应用层：主循环时间片调度、急停/失联/ARM 状态机、左右轮目标合成、
  *          50 Hz 上行控制帧与下行遥测解析、OLED 五行显示渲染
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

/* OLED 布局：5 行 × 12 px 字高，行起点 y = 0/13/26/39/52；行缓冲 32 字节（最长行 22 字节） */
#define APP_UI_LINE_STEP 13U
#define APP_UI_LINE_SIZE 32U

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
static int16_t s_left_target_mm_s;  /* 发送目标：左侧两轮（mm/s），失联/急停/未 ARM 清零 */
static int16_t s_right_target_mm_s; /* 发送目标：右侧两轮（mm/s） */
static int16_t s_ui_left_mm_s;      /* 显示目标：左侧两轮（mm/s），不受链路状态影响 */
static int16_t s_ui_right_mm_s;     /* 显示目标：右侧两轮（mm/s） */
static uint8_t s_tx_seq;            /* 上行帧序号（每帧 +1，0–255 回绕） */
static uint8_t s_ui_page;           /* 下一待发送的 OLED 页号 */
static ProtoTelemetry s_telemetry;  /* 最近一帧合法遥测 */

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

/* mm/s → m/s 两位小数文本（0.01 m/s 四舍五入）；with_sign 为真时正数带 '+' */
static void app_format_mps(char *buf, size_t size, int16_t speed_mm_s, bool with_sign)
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

/* 处理本拍新按下边沿：K5/K6 调速上限；K12 急停锁存或（摇杆回中时）解除 */
static void app_handle_keys(uint16_t pressed)
{
    if ((pressed & KEY_BIT_K5) != 0U)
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

    if ((pressed & KEY_BIT_K6) != 0U)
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
    }
}

/* 每 10 ms 更新链路/遥测超时与回中自动使能 */
static void app_update_state(uint32_t now)
{
    s_link_ok = ((uint32_t)(now - s_last_ack_ms) <= APP_LINK_TIMEOUT_MS);
    s_telemetry_fresh = s_telemetry_seen
                        && ((uint32_t)(now - s_last_telemetry_ms) <= APP_TELEMETRY_TIMEOUT_MS);

    if (!s_estop && !s_armed && joystick_get()->centered)
    {
        s_armed = true; /* 上电或退出急停后：摇杆回中自动使能 */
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
   发送目标再加安全门：ARM、非急停、链路正常才输出，否则强制 0 */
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

    if (!s_armed || s_estop || !s_link_ok)
    {
        s_left_target_mm_s = 0;
        s_right_target_mm_s = 0;
        return;
    }
    s_left_target_mm_s = left_local;
    s_right_target_mm_s = right_local;
}

/* 20 ms 节拍：组装并发送 32 字节控制帧，读取 ACK 与遥测载荷 */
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
        }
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

/* 100 ms 节拍：重建 5 行显示帧缓冲（实际发送由 10 ms 节拍逐页完成） */
static void app_ui_render(void)
{
    char line[APP_UI_LINE_SIZE];
    char left_str[12];
    char right_str[12];
    char speed_str[12];
    uint32_t limit_centi;
    unsigned long whole;
    unsigned long frac;

    oled_clear();

    /* 行 0（y=0）：状态 */
    oled_draw_text(0U, 0U, app_status_text());

    /* 行 1（y=13）：速度上限 */
    limit_centi = ((uint32_t)s_vmax_mm_s + 5U) / 10U;
    whole = (unsigned long)(limit_centi / 100U);
    frac = (unsigned long)(limit_centi % 100U);
    app_format(line, sizeof(line), "上限 %lu.%02lu m/s", whole, frac);
    oled_draw_text(0U, (uint8_t)(1U * APP_UI_LINE_STEP), line);

    /* 行 2（y=26）：左右本地目标速度（带符号，失联时仍随摇杆显示） */
    app_format_mps(left_str, sizeof(left_str), s_ui_left_mm_s, true);
    app_format_mps(right_str, sizeof(right_str), s_ui_right_mm_s, true);
    app_format(line, sizeof(line), "目标 L%s R%s", left_str, right_str);
    oled_draw_text(0U, (uint8_t)(2U * APP_UI_LINE_STEP), line);

    /* 行 3（y=39）：车端实测平均速度（遥测新鲜才显示，否则 --） */
    if (s_telemetry_fresh)
    {
        app_format_mps(speed_str, sizeof(speed_str), s_telemetry.speed_mm_s, false);
        app_format(line, sizeof(line), "实际 %s m/s", speed_str);
    }
    else
    {
        app_format(line, sizeof(line), "实际 --");
    }
    oled_draw_text(0U, (uint8_t)(3U * APP_UI_LINE_STEP), line);

    /* 行 4（y=52）：ToF 最近有效距离（无效/未就绪显示 ---） */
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
    s_ui_page = 0U;
    s_oled_ready = false;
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

    /* 10 ms：输入采集 → 状态机 → 目标 → 外设重试 → OLED 刷新一页 */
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
            (void)oled_send_page(s_ui_page);
            s_ui_page++;
            if (s_ui_page >= OLED_PAGE_COUNT) s_ui_page = 0U;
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
    if ((uint32_t)(now - s_last_ui_ms) >= APP_TICK_UI_MS)
    {
        s_last_ui_ms = now;
        if (s_oled_ready)
        {
            app_ui_render();
        }
    }
}
