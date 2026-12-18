/**
  * @file    app_params.c
  * @brief   参数表：默认值、内部 Flash 追加日志加载/保存
  *          （仅保存两个速度 + steer_kp/kp2/kd/kd2 共 6 个 float）
  * @author  sdadz-luo
  */

#include "headline.h"

/* ======================== 默认参数 ======================== */
#define APP_DEFAULT_CRUISE_SPEED_MPS 1.30f
#define APP_DEFAULT_TURN_SPEED_MPS   0.90f

/* 速度环参数不保存、不在菜单中调整，按需在此处修改默认值 */
#define APP_DEFAULT_SPEED_KP         0.0f
#define APP_DEFAULT_SPEED_KI         0.0f
#define APP_DEFAULT_SPEED_KD         0.0f
#define APP_DEFAULT_SPEED_OUT_LIMIT  12750.0f
#define APP_DEFAULT_SPEED_DEAD       0.0f

#define APP_DEFAULT_STEER_KP         0.0f
#define APP_DEFAULT_STEER_KP2        0.0f
#define APP_DEFAULT_STEER_KD         0.0f
#define APP_DEFAULT_STEER_KD2        0.0f
#define APP_DEFAULT_STEER_ERR_LIMIT  1.00f
#define APP_DEFAULT_STEER_OUT_LIMIT  0.50f
#define APP_DEFAULT_STEER_DEAD       0.00f

/* ======================== 内部 Flash 日志区 ========================
   STM32H750 只有一个 128 KB 用户扇区（Sector 0），不能擦除存参数；
   利用末尾 16 KB 做只追加日志，每条记录 64 B（2 个 32 B Flash word），
   初始为 0xFF，直接编程下一个空槽，不擦除、不触碰固件。 */
#define APP_FLASH_PARAM_BASE     0x0801C000UL
#define APP_FLASH_PARAM_BYTES    0x4000UL
#define APP_FLASH_RECORD_BYTES   64UL
#define APP_FLASH_SLOT_COUNT     (APP_FLASH_PARAM_BYTES / APP_FLASH_RECORD_BYTES)

#define APP_FLASH_MAGIC          0x50415231UL /* "PAR1" */
#define APP_FLASH_VERSION        1U
#define APP_FLASH_WAIT_LOOPS     1000000UL

/* 持久化的 6 个 float（24 B） */
typedef struct
{
    float cruise_speed_mps;
    float turn_speed_mps;
    float steer_kp;
    float steer_kp2;
    float steer_kd;
    float steer_kd2;
} AppParamsStored;

/* 一条 Flash 记录：16 B 头 + 24 B 数据 + 24 B 填充 = 64 B（32 B 对齐） */
typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t payload_size;
    uint32_t seq;
    uint32_t crc32;
    AppParamsStored data;
    uint32_t pad[6];
} AppParamsRecord;

/* 记录布局必须正好 64 B（2 个 32 B Flash word），改字段时编译期报错 */
typedef char app_params_record_size_check[(sizeof(AppParamsRecord) == APP_FLASH_RECORD_BYTES) ? 1 : -1];

AppParams g_app_params;

/* Flash 日志区运行时状态（app_params_init 扫描后更新，仅 RAM） */
static uint32_t s_record_seq;
static uint32_t s_next_slot;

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

static void app_params_apply_saved(const AppParamsStored *saved)
{
    g_app_params.cruise_speed_mps = saved->cruise_speed_mps;
    g_app_params.turn_speed_mps = saved->turn_speed_mps;
    g_app_params.steer_kp = saved->steer_kp;
    g_app_params.steer_kp2 = saved->steer_kp2;
    g_app_params.steer_kd = saved->steer_kd;
    g_app_params.steer_kd2 = saved->steer_kd2;
}

static void app_params_load_flash(void)
{
    const AppParamsRecord *slot_ptr;
    AppParamsRecord best;
    uint32_t slot;
    uint32_t best_seq = 0U;
    bool found = false;

    s_record_seq = 0U;
    s_next_slot = APP_FLASH_SLOT_COUNT;

    /* Flash 日志区可能在 D-Cache 中留有旧数据，先整段失效 */
    SCB_InvalidateDCache_by_Addr((volatile void *)APP_FLASH_PARAM_BASE,
                                 (int32_t)APP_FLASH_PARAM_BYTES);

    for (slot = 0U; slot < APP_FLASH_SLOT_COUNT; slot++)
    {
        slot_ptr = (const AppParamsRecord *)(uintptr_t)(APP_FLASH_PARAM_BASE +
                                                       slot * APP_FLASH_RECORD_BYTES);

        if (slot_ptr->magic == 0xFFFFFFFFUL)
        {
            /* 第一条空槽即追加位置；顺序追加，后面也都应为空 */
            if (s_next_slot == APP_FLASH_SLOT_COUNT) s_next_slot = slot;
            continue;
        }
        if ((slot_ptr->magic != APP_FLASH_MAGIC) ||
            (slot_ptr->version != APP_FLASH_VERSION) ||
            (slot_ptr->payload_size != (uint16_t)sizeof(AppParamsStored)))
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
    if (found) app_params_apply_saved(&best.data);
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
    bool ok;
    bool program_attempted = false;

    if (s_next_slot >= APP_FLASH_SLOT_COUNT) return false;

    address = (uint32_t)(APP_FLASH_PARAM_BASE + s_next_slot * APP_FLASH_RECORD_BYTES);

    memset(&record, 0, sizeof(record));
    record.magic = APP_FLASH_MAGIC;
    record.version = APP_FLASH_VERSION;
    record.payload_size = (uint16_t)sizeof(AppParamsStored);
    record.seq = s_record_seq + 1UL;
    record.data.cruise_speed_mps = g_app_params.cruise_speed_mps;
    record.data.turn_speed_mps = g_app_params.turn_speed_mps;
    record.data.steer_kp = g_app_params.steer_kp;
    record.data.steer_kp2 = g_app_params.steer_kp2;
    record.data.steer_kd = g_app_params.steer_kd;
    record.data.steer_kd2 = g_app_params.steer_kd2;
    record.crc32 = app_params_record_crc(&record);

    primask = __get_PRIMASK();
    __disable_irq();
    ok = (HAL_FLASH_Unlock() == HAL_OK);
    if (ok)
    {
        program_attempted = true;
        ok = app_params_program_flashword(address, (const uint32_t *)&record);
        if (ok)
        {
            ok = app_params_program_flashword(address + 32UL,
                                              ((const uint32_t *)&record) + 8);
        }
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
