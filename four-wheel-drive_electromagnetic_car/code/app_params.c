/**
  * @file    app_params.c
  * @brief   全部可调参数默认值与内部 Flash 追加日志加载/保存（仅 6 个持久化参数）
  * @author  sdadz-luo
  */

#include "headline.h"

/* ---- 默认参数：除菜单可调的两速度与转向 4 增益外，其余参数不进菜单/Flash；
        统一在本文件 APP_DEFAULT_* 宏修改后重新编译（app_params_restore_defaults() 写入 g_app_params）；
        速度单位 m/s（菜单 0.01 m/s 步进、显示两位小数）。
        参数逐项说明（字段/单位/默认值/菜单与 Flash 归属）见 docs/二级项目整体方案规划.md 5.5。
        注意：已保存到 Flash 的 6 个参数（两速度 + 转向 4 增益）启动时覆盖此处默认值，
        回默认值需在菜单“恢复默认（再保存）”或重新下载固件（擦除日志区） ---- */
#define APP_DEFAULT_CRUISE_SPEED_MPS 0.0f /* 直道巡航（m/s） */
#define APP_DEFAULT_TURN_SPEED_MPS   0.0f /* 弯道/圆环（m/s） */

/* 速度环参数不保存、不在菜单中调整（只改此处默认值） */
#define APP_DEFAULT_SPEED_KP         0.0f     /* 速度环比例增益（按每次调用计） */
#define APP_DEFAULT_SPEED_KI         0.0f     /* 速度环积分增益（按每次调用计） */
#define APP_DEFAULT_SPEED_KD         0.0f     /* 速度环微分增益（按每次调用计） */
#define APP_DEFAULT_SPEED_OUT_LIMIT  0.85f /* 输出限幅：PWM 占空比比例（±0.85 = 85%；ctrl 乘 MOTOR_PWM_PERIOD 转 CCR，驱动硬限幅 85%） */
#define APP_DEFAULT_SPEED_DEAD       0.0f     /* 误差死区（m/s），0 表示不启用 */

#define APP_DEFAULT_STEER_KP         0.0f  /* 转向环线性比例 */
#define APP_DEFAULT_STEER_KP2        0.0f  /* 转向环非线性比例（作用在 e*|e| 上） */
#define APP_DEFAULT_STEER_KD         0.0f  /* 转向环误差微分 */
#define APP_DEFAULT_STEER_KD2        0.0f  /* 转向环测：横偏天然在 [-1,1]，取 1.0 即不额外截断 */
#define APP_DEFAULT_STEER_OUT_LIMIT  0.0f /* 差速限幅 量值微分（陀螺仪角速度） */
#define APP_DEFAULT_STEER_ERR_LIMIT  1.00f /* 误差限幅Δv（m/s，对称），0 表示不限 */
#define APP_DEFAULT_STEER_DEAD       0.00f /* 转向误差死区（|err|≤dead 仅保留 kd2 阻尼），0 不启用 */

/* 定距跟随（ToF 位置环演示）参数：不进菜单/Flash，只改此处默认值；量值待实车整定 */
#define APP_DEFAULT_HOLD_TARGET_MM     150.0f /* 目标距离：前方目标板 10–20 cm */
#define APP_DEFAULT_HOLD_DEAD_MM       10.0f  /* 距离死区 ±10 mm */
#define APP_DEFAULT_HOLD_KP            1.0f   /* 位置比例：误差 0.1 m → 0.1 m/s */
#define APP_DEFAULT_HOLD_KD            0.2f   /* 速度阻尼：抑制接近目标时的超调 */
#define APP_DEFAULT_HOLD_MAX_SPEED_MPS 0.30f  /* 演示低速限幅 ±0.30 m/s */

/* 电磁幅值有效性判据（em_track）：不进菜单/Flash，只改此处默认值；
   总幅值下限 2000（四通道合计，约平均 0.025 V/通道），饱和阈值对应 16 位 ADC 满量程 65535；
   循迹对（左右向 CH1+CH2）幅值低于下限时 err 也置 0；装车后按实测标定 */
#define APP_DEFAULT_EM_SUM_MIN             2000.0f /* 四通道总幅值下限（ADC 计数） */
#define APP_DEFAULT_EM_ADC_SAT_THRESHOLD   65000U  /* 单通道饱和阈值（ADC 计数） */

/* 赛道元素检测（ctrl，方案 C 线圈布局：左右向对给 err，前后向对给元素对占比与左右不平衡度）：不进菜单/Flash，
   只改此处默认值；阈值/拍数/角度/圆环电感加权初值，装车后按实测 err、element_ratio、element_side、element_imbalance、陀螺转角与 VOFA 波形标定 */
#define APP_DEFAULT_CURVE_ERR_ENTER        0.15f  /* |err| 达到则进普通弯道（左右向对差比和；中间 ±22 mm 对最大 |err|≈0.28，待实车重标） */
#define APP_DEFAULT_CURVE_ERR_EXIT         0.10f  /* |err| 低于则回直道（迟滞带） */
#define APP_DEFAULT_ELEMENT_ENTER_RATIO    0.30f  /* 单侧元素强信号门限（element_ratio，用于识别切点/口） */
#define APP_DEFAULT_ELEMENT_EXIT_RATIO     0.15f  /* 强信号消失门限（迟滞带） */
#define APP_DEFAULT_ELEMENT_IMBALANCE_MIN  0.50f  /* 左右不平衡度下限 |CH0−CH3|/(CH0+CH3)：低于判双侧导线（十字，不触发） */
#define APP_DEFAULT_ELEMENT_ENTRY_WEIGHT   1.80f  /* 入环阶段转向侧 CH1/CH2 归一化电感加权系数（1.0 不启用） */
#define APP_DEFAULT_ELEMENT_RING_WEIGHT    1.30f  /* 圆环内转向侧 CH1/CH2 归一化电感加权系数（1.0 不启用） */
#define APP_DEFAULT_ELEMENT_EXIT_WEIGHT    1.30f  /* 出环阶段反侧 CH1/CH2 归一化电感加权系数（1.0 不启用） */

#define APP_DEFAULT_ELEMENT_CONFIRM_TICKS  5U     /* 口信号/直弯连续确认 5 拍 = 50 ms */
#define APP_DEFAULT_ROUNDABOUT_ENTRY_ARM_DIST_M    0.35f  /* 首口后至少行驶 0.35 m 才接受第二口为入环 */
#define APP_DEFAULT_ROUNDABOUT_ENTRY_TIMEOUT_DIST_M 1.20f /* 首口后超过 1.2 m 未入环则复位 */
#define APP_DEFAULT_ROUNDABOUT_ENTRY_ANGLE_DEG     60.0f  /* 入环强加权持续累计转角（deg） */
#define APP_DEFAULT_ROUNDABOUT_EXIT_ARM_DIST_M     0.50f  /* 入环后至少行驶 0.5 m 才允许出环 */
#define APP_DEFAULT_ROUNDABOUT_EXIT_DEG            330.0f /* 无出环口信号时累计转角接近一圈且误差回落 → 出环 */
#define APP_DEFAULT_ROUNDABOUT_EXIT_HOLD_DIST_M    0.30f  /* 出环反向加权持续距离（m），结束后回直道 */
#define APP_DEFAULT_ELEMENT_ANGLE_LIMIT_DEG 450.0f /* 累计转角限幅，防丢线空转/积分漂移 */
#define APP_DEFAULT_EM_INVALID_STOP_TICKS  50U    /* 电磁连续无效 50 拍 = 500 ms → 基础目标 0 */

/* ---- 内部 Flash 日志区：H750 仅一个 128 KB 扇区且运行期不能擦除，
        用末尾 16 KB（16 KB=512×32 B，不链接进固件）做只追加日志，初始全 0xFF ---- */
#define APP_FLASH_PARAM_BASE     0x0801C000UL /* 日志区起址（固件 112 KB 之后） */
#define APP_FLASH_PARAM_BYTES    0x4000UL     /* 日志区大小 16 KB */
#define APP_FLASH_RECORD_BYTES   32UL         /* 单条记录 32 B = 1 个 Flash word */
#define APP_FLASH_SLOT_COUNT     (APP_FLASH_PARAM_BYTES / APP_FLASH_RECORD_BYTES) /* 512 槽 */

#define APP_FLASH_MAGIC          0xA5U        /* 与空槽 0xFF 区分 */
#define APP_FLASH_VERSION        4U           /* 格式版本：v4 速度为真实速度 m/s 语义，不匹配跳过 */
#define APP_FLASH_WAIT_LOOPS     1000000UL    /* Flash 忙等待上限 */

#define APP_PARAMS_SAVED_COUNT   6U           /* 记录数据：6 个 float = 24 B */

/* 一条 Flash 记录：8 B 头 + 24 B 数据 = 32 B（1 个 Flash word，无隐式填充） */
typedef struct
{
    uint8_t  magic;        /* APP_FLASH_MAGIC：与空槽（0xFF）区分 */
    uint8_t  version;      /* 记录格式版本（APP_FLASH_VERSION） */
    uint16_t seq;          /* 递增序号，512 槽内不会回绕；加载时取最大 */
    uint32_t crc32;        /* 覆盖本记录除该字段外全部字节的 CRC32 */
    float    data[APP_PARAMS_SAVED_COUNT]; /* 0/1 两速度（m/s），2–5 转向 4 增益（见 s_saved_fields） */
} AppParamsRecord;

/* 记录布局必须正好 32 B（1 个 Flash word），改字段时编译期报错 */
typedef char app_params_record_size_check[2 * (sizeof(AppParamsRecord) == APP_FLASH_RECORD_BYTES) - 1];

/* 全局唯一参数表（单一事实源） */
AppParams g_app_params;

/* 转向 4 增益字段指针（直接引用 g_app_params；记录 data[0..1] 两速度显式转换） */
static float *const s_saved_fields[4] = {
    &g_app_params.steer_kp,
    &g_app_params.steer_kp2,
    &g_app_params.steer_kd,
    &g_app_params.steer_kd2,
};

static uint16_t s_record_seq; /* 最新有效记录 seq */
static uint16_t s_next_slot;  /* 下一可写槽；=SLOT_COUNT 表示日志满 */

static uint32_t app_params_crc32(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;
    uint32_t i;
    uint8_t bit;

    for (i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 1U) != 0U) crc = (crc >> 1) ^ 0xEDB88320UL;
            else crc >>= 1;
        }
    }
    return ~crc;
}

static uint32_t app_params_record_crc(const AppParamsRecord *record)
{
    AppParamsRecord temp = *record;

    temp.crc32 = 0UL;
    return app_params_crc32((const uint8_t *)&temp, (uint32_t)sizeof(temp));
}

/* Flash word 编程必须在 RAM 执行：H750 单 bank 编程时不能从 Flash 取指。
   调用方已 HAL_FLASH_Unlock 并关中断；内部只做寄存器操作/忙等，不调用 Flash 内函数 */
__attribute__((section(".ramfunc"), noinline))
static bool app_params_program_flashword(uint32_t address, const uint32_t *data)
{
    uint32_t i;
    uint32_t timeout;

    /* 等 Flash 空闲并清错误标志 */
    for (timeout = 0U; timeout < APP_FLASH_WAIT_LOOPS; timeout++)
    {
        if ((FLASH->SR1 & FLASH_FLAG_QW_BANK1) == 0U) break;
    }
    if ((FLASH->SR1 & FLASH_FLAG_QW_BANK1) != 0U) return false;
    FLASH->SR1 = FLASH_FLAG_EOP_BANK1 | FLASH_FLAG_ALL_ERRORS_BANK1;

    SET_BIT(FLASH->CR1, FLASH_CR_PG);
    __ISB();
    __DSB();
    for (i = 0U; i < 8U; i++)
    {
        ((volatile uint32_t *)address)[i] = data[i];
    }
    __ISB();
    __DSB();

    for (timeout = 0U; timeout < APP_FLASH_WAIT_LOOPS; timeout++)
    {
        if ((FLASH->SR1 & FLASH_FLAG_QW_BANK1) == 0U) break;
    }
    CLEAR_BIT(FLASH->CR1, FLASH_CR_PG);
    __ISB();
    __DSB();

    if ((FLASH->SR1 & FLASH_FLAG_ALL_ERRORS_BANK1) != 0U)
    {
        FLASH->SR1 = FLASH_FLAG_ALL_ERRORS_BANK1;
        return false;
    }
    FLASH->SR1 = FLASH_FLAG_EOP_BANK1;
    return (timeout < APP_FLASH_WAIT_LOOPS);
}

/* Flash 中速度直接以 m/s 的 float 保存/恢复（计算不舍入，显示两位小数） */
static void app_params_apply_saved(const float saved[APP_PARAMS_SAVED_COUNT])
{
    uint8_t i;

    g_app_params.cruise_speed_mps = saved[0];
    g_app_params.turn_speed_mps = saved[1];
    for (i = 0U; i < 4U; i++)
    {
        *s_saved_fields[i] = saved[2U + i];
    }
}

static void app_params_load_flash(void)
{
    const AppParamsRecord *slot_ptr;
    AppParamsRecord best;
    uint32_t slot;
    uint16_t best_seq = 0U;
    bool found = false;

    s_record_seq = 0U;
    s_next_slot = (uint16_t)APP_FLASH_SLOT_COUNT;

    /* 日志区可能命中 D-Cache，先整段失效再扫描 */
    SCB_InvalidateDCache_by_Addr((volatile void *)APP_FLASH_PARAM_BASE,
                                 (int32_t)APP_FLASH_PARAM_BYTES);

    for (slot = 0U; slot < APP_FLASH_SLOT_COUNT; slot++)
    {
        slot_ptr = (const AppParamsRecord *)(uintptr_t)(APP_FLASH_PARAM_BASE +
                                                       slot * APP_FLASH_RECORD_BYTES);

        if (slot_ptr->magic == 0xFFU)
        {
            /* 顺序追加：首个空槽即下一写入位置 */
            if (s_next_slot == APP_FLASH_SLOT_COUNT) s_next_slot = (uint16_t)slot;
            continue;
        }
        if ((slot_ptr->magic != APP_FLASH_MAGIC) ||
            (slot_ptr->version != APP_FLASH_VERSION))
        {
            continue;
        }
        if (app_params_record_crc(slot_ptr) != slot_ptr->crc32) continue;

        if (!found || (slot_ptr->seq > best_seq))
        {
            best = *slot_ptr;
            best_seq = slot_ptr->seq;
            found = true;
        }
    }

    s_record_seq = best_seq;
    if (found) app_params_apply_saved(best.data);
}

void app_params_restore_defaults(void)
{
    g_app_params.cruise_speed_mps = APP_DEFAULT_CRUISE_SPEED_MPS;
    g_app_params.turn_speed_mps = APP_DEFAULT_TURN_SPEED_MPS;

    g_app_params.speed_kp = APP_DEFAULT_SPEED_KP;
    g_app_params.speed_ki = APP_DEFAULT_SPEED_KI;
    g_app_params.speed_kd = APP_DEFAULT_SPEED_KD;
    g_app_params.speed_out_limit = APP_DEFAULT_SPEED_OUT_LIMIT;
    g_app_params.speed_dead = APP_DEFAULT_SPEED_DEAD;

    g_app_params.steer_kp = APP_DEFAULT_STEER_KP;
    g_app_params.steer_kp2 = APP_DEFAULT_STEER_KP2;
    g_app_params.steer_kd = APP_DEFAULT_STEER_KD;
    g_app_params.steer_kd2 = APP_DEFAULT_STEER_KD2;
    g_app_params.steer_err_limit = APP_DEFAULT_STEER_ERR_LIMIT;
    g_app_params.steer_out_limit = APP_DEFAULT_STEER_OUT_LIMIT;
    g_app_params.steer_dead = APP_DEFAULT_STEER_DEAD;

    g_app_params.hold_target_mm = APP_DEFAULT_HOLD_TARGET_MM;
    g_app_params.hold_dead_mm = APP_DEFAULT_HOLD_DEAD_MM;
    g_app_params.hold_kp = APP_DEFAULT_HOLD_KP;
    g_app_params.hold_kd = APP_DEFAULT_HOLD_KD;
    g_app_params.hold_max_speed_mps = APP_DEFAULT_HOLD_MAX_SPEED_MPS;

    g_app_params.em_sum_min = APP_DEFAULT_EM_SUM_MIN;
    g_app_params.em_adc_sat_threshold = APP_DEFAULT_EM_ADC_SAT_THRESHOLD;

    g_app_params.curve_err_enter = APP_DEFAULT_CURVE_ERR_ENTER;
    g_app_params.curve_err_exit = APP_DEFAULT_CURVE_ERR_EXIT;
    g_app_params.element_enter_ratio = APP_DEFAULT_ELEMENT_ENTER_RATIO;
    g_app_params.element_exit_ratio = APP_DEFAULT_ELEMENT_EXIT_RATIO;
    g_app_params.element_imbalance_min = APP_DEFAULT_ELEMENT_IMBALANCE_MIN;
    g_app_params.element_entry_weight = APP_DEFAULT_ELEMENT_ENTRY_WEIGHT;
    g_app_params.element_ring_weight = APP_DEFAULT_ELEMENT_RING_WEIGHT;
    g_app_params.element_exit_weight = APP_DEFAULT_ELEMENT_EXIT_WEIGHT;
    g_app_params.element_confirm_ticks = APP_DEFAULT_ELEMENT_CONFIRM_TICKS;
    g_app_params.roundabout_entry_arm_dist_m = APP_DEFAULT_ROUNDABOUT_ENTRY_ARM_DIST_M;
    g_app_params.roundabout_entry_timeout_dist_m = APP_DEFAULT_ROUNDABOUT_ENTRY_TIMEOUT_DIST_M;
    g_app_params.roundabout_entry_angle_deg = APP_DEFAULT_ROUNDABOUT_ENTRY_ANGLE_DEG;
    g_app_params.roundabout_exit_arm_dist_m = APP_DEFAULT_ROUNDABOUT_EXIT_ARM_DIST_M;
    g_app_params.roundabout_exit_deg = APP_DEFAULT_ROUNDABOUT_EXIT_DEG;
    g_app_params.roundabout_exit_hold_dist_m = APP_DEFAULT_ROUNDABOUT_EXIT_HOLD_DIST_M;
    g_app_params.element_angle_limit_deg = APP_DEFAULT_ELEMENT_ANGLE_LIMIT_DEG;
    g_app_params.em_invalid_stop_ticks = APP_DEFAULT_EM_INVALID_STOP_TICKS;
}

void app_params_init(void)
{
    app_params_restore_defaults();
    app_params_load_flash();
}

bool app_params_save(void)
{
    AppParamsRecord record;
    AppParamsRecord *check;
    uint32_t address;
    uint32_t primask;
    uint8_t i;
    bool ok;
    bool program_attempted = false;

    if (s_next_slot >= APP_FLASH_SLOT_COUNT) return false;

    address = (uint32_t)(APP_FLASH_PARAM_BASE + s_next_slot * APP_FLASH_RECORD_BYTES);

    memset(&record, 0, sizeof(record));
    record.magic = APP_FLASH_MAGIC;
    record.version = APP_FLASH_VERSION;
    record.seq = (uint16_t)(s_record_seq + 1U);
    record.data[0] = g_app_params.cruise_speed_mps;
    record.data[1] = g_app_params.turn_speed_mps;
    for (i = 0U; i < 4U; i++)
    {
        record.data[2U + i] = *s_saved_fields[i];
    }
    record.crc32 = app_params_record_crc(&record);

    primask = __get_PRIMASK();
    __disable_irq();
    ok = (HAL_FLASH_Unlock() == HAL_OK);
    if (ok)
    {
        program_attempted = true;
        ok = app_params_program_flashword(address, (const uint32_t *)&record);
    }
    (void)HAL_FLASH_Lock();
    __set_PRIMASK(primask);
    if (!ok)
    {
        /* 已进入编程则该槽可能被写过，跳过；仅解锁失败时保留空槽 */
        if (program_attempted && (s_next_slot < APP_FLASH_SLOT_COUNT)) s_next_slot++;
        return false;
    }

    SCB_InvalidateDCache_by_Addr((volatile void *)address, (int32_t)sizeof(record));
    check = (AppParamsRecord *)(uintptr_t)address;
    if ((check->magic != APP_FLASH_MAGIC) ||
        (check->version != APP_FLASH_VERSION) ||
        (check->seq != record.seq) ||
        (app_params_record_crc(check) != record.crc32))
    {
        s_next_slot++;
        return false;
    }

    s_record_seq = record.seq;
    s_next_slot++;
    return true;
}
