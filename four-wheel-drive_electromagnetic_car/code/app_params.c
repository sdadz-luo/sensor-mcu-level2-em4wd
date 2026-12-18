/**
  * @file    app_params.c
  * @brief   参数表：默认值、内部 Flash 追加日志加载/保存
  *          （仅保存两个速度 + steer_kp/kp2/kd/kd2 共 6 个 float）
  * @author  sdadz-luo
  */

#include "headline.h"

/* ======================== 默认参数 ======================== */
#define APP_DEFAULT_CRUISE_SPEED_MPS 0.0f /* 直道巡航速度默认值（m/s） */
#define APP_DEFAULT_TURN_SPEED_MPS   0.0f /* 弯道/直角弯速度默认值（m/s） */

/* 速度环参数不保存、不在菜单中调整，按需在此处修改默认值 */
#define APP_DEFAULT_SPEED_KP         0.0f     /* 速度环比例增益（按每次调用计） */
#define APP_DEFAULT_SPEED_KI         0.0f     /* 速度环积分增益（按每次调用计） */
#define APP_DEFAULT_SPEED_KD         0.0f     /* 速度环微分增益（按每次调用计） */
#define APP_DEFAULT_SPEED_OUT_LIMIT  12750.0f /* 输出限幅：PWM 比较值（±12750 = 85% 占空比） */
#define APP_DEFAULT_SPEED_DEAD       0.0f     /* 误差死区（计数/5 ms），0 表示不启用 */

#define APP_DEFAULT_STEER_KP         0.0f  /* 转向环线性比例 */
#define APP_DEFAULT_STEER_KP2        0.0f  /* 转向环非线性比例（作用在 e*|e| 上） */
#define APP_DEFAULT_STEER_KD         0.0f  /* 转向环误差微分 */
#define APP_DEFAULT_STEER_KD2        0.0f  /* 转向环测量值微分（陀螺仪角速度） */
#define APP_DEFAULT_STEER_ERR_LIMIT  1.00f /* 误差限幅，略大于横偏上限 1.0 */
#define APP_DEFAULT_STEER_OUT_LIMIT  0.0f /* 输出限幅：差速 Δv（m/s，对称） */
#define APP_DEFAULT_STEER_DEAD       0.00f /* 死区，0 表示不启用 */

/* ======================== 内部 Flash 日志区 ========================
   STM32H750 只有一个 128 KB 用户扇区（Sector 0），不能擦除存参数；
   利用末尾 16 KB 做只追加日志，每条记录 32 B（1 个 32 B Flash word），
   初始为 0xFF，直接编程下一个空槽，不擦除、不触碰固件。 */
#define APP_FLASH_PARAM_BASE     0x0801C000UL /* 参数日志区起始地址：固件 112 KB 之后 */
#define APP_FLASH_PARAM_BYTES    0x4000UL     /* 日志区大小：Flash 末尾 16 KB */
#define APP_FLASH_RECORD_BYTES   32UL         /* 单条记录 32 B（1 个 32 B Flash word） */
#define APP_FLASH_SLOT_COUNT     (APP_FLASH_PARAM_BYTES / APP_FLASH_RECORD_BYTES) /* 日志槽总数 512 */

#define APP_FLASH_MAGIC          0xA5U        /* 非 0xFF，标记已写入的有效槽 */
#define APP_FLASH_VERSION        2U           /* 记录格式版本，不匹配的记录加载时跳过 */
#define APP_FLASH_WAIT_LOOPS     1000000UL    /* Flash 忙等待上限循环次数 */

#define APP_PARAMS_SAVED_COUNT 6U /* 持久化到 Flash 的参数个数（6 个 float = 24 B） */

/* 一条 Flash 记录：8 B 头 + 24 B 数据 = 32 B（1 个 Flash word，无隐式填充） */
typedef struct
{
    uint8_t  magic;        /* APP_FLASH_MAGIC：与空槽（0xFF）区分 */
    uint8_t  version;      /* 记录格式版本（APP_FLASH_VERSION） */
    uint16_t seq;          /* 递增序号，512 槽内不会回绕；加载时取最大 */
    uint32_t crc32;        /* 覆盖本记录除该字段外全部字节的 CRC32 */
    float    data[APP_PARAMS_SAVED_COUNT]; /* 持久化参数值，字段顺序见 s_saved_fields */
} AppParamsRecord;

/* 记录布局必须正好 32 B（1 个 Flash word），改字段时编译期报错 */
typedef char app_params_record_size_check[(sizeof(AppParamsRecord) == APP_FLASH_RECORD_BYTES) ? 1 : -1];

/* 全局参数表实例：app_params_init 填充后供菜单编辑与控制环读取 */
AppParams g_app_params;

/* 持久化字段引用表：直接引用 g_app_params 成员，Flash 记录不再重复定义同名字段结构；
   表格顺序即记录 data[] 的顺序，改动须同步 APP_FLASH_VERSION */
static float *const s_saved_fields[APP_PARAMS_SAVED_COUNT] = {
    &g_app_params.cruise_speed_mps,
    &g_app_params.turn_speed_mps,
    &g_app_params.steer_kp,
    &g_app_params.steer_kp2,
    &g_app_params.steer_kd,
    &g_app_params.steer_kd2,
};

/* Flash 日志区运行时状态（app_params_init 扫描后更新，仅 RAM） */
static uint16_t s_record_seq; /* 最新有效记录的 seq，下次保存递增（512 槽内不会回绕） */
static uint16_t s_next_slot;  /* 下一个可写槽下标，等于 APP_FLASH_SLOT_COUNT 表示日志已满 */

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

/*
 * 在 AXI SRAM 中执行：H750 单 bank 编程 Flash 时不能从内部 Flash 取指，
 * 因此把 Flash word 写入与忙等待放在 .ramfunc 段（scatter 已放到 RAM）。
 * 调用前须 HAL_FLASH_Unlock，关中断；不调用任何 Flash 中的函数。
 */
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

static void app_params_apply_saved(const float saved[APP_PARAMS_SAVED_COUNT])
{
    uint8_t i;

    for (i = 0U; i < APP_PARAMS_SAVED_COUNT; i++)
    {
        *s_saved_fields[i] = saved[i];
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

    /* Flash 日志区可能在 D-Cache 中留有旧数据，先整段失效 */
    SCB_InvalidateDCache_by_Addr((volatile void *)APP_FLASH_PARAM_BASE,
                                 (int32_t)APP_FLASH_PARAM_BYTES);

    for (slot = 0U; slot < APP_FLASH_SLOT_COUNT; slot++)
    {
        slot_ptr = (const AppParamsRecord *)(uintptr_t)(APP_FLASH_PARAM_BASE +
                                                       slot * APP_FLASH_RECORD_BYTES);

        if (slot_ptr->magic == 0xFFU)
        {
            /* 第一条空槽即追加位置；顺序追加，后面也都应为空 */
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
    for (i = 0U; i < APP_PARAMS_SAVED_COUNT; i++)
    {
        record.data[i] = *s_saved_fields[i];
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
        /* 进入编程流程后该槽可能已被写过，跳过避免下次重复写脏槽；
           仅解锁失败时槽仍为空，不浪费槽位 */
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
