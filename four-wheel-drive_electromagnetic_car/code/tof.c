/**
  * @file    tof.c
  * @brief   前置 ToF 驱动（JH-dT2510-I2C，VL53L3CX，I2C2：PB10/PB11，400 kHz，XSHUT=PA8）
  *          基于 code/vl53l3cx/ 下 ST VL53L3CX ULD（经 vl53l3cx BSP 封装）的工程适配层；
  *          ULD 平台延时/超时用 HAL_GetTick，阻塞 I2C 用 HAL 超时，仅主循环调用
  * @author  sdadz-luo
  */

#include "headline.h"

/* XSHUT（CubeMX 配推挽输出，初始 High；模块内 10 kΩ 上拉，主板无下拉） */
#define TOF_XSHUT_PORT GPIOA
#define TOF_XSHUT_PIN  GPIO_PIN_8

/* HAL I2C 单次传输超时：ULD 一次最多 256 字节，@400 kHz 约 6 ms，取 100 ms 余量 */
#define TOF_I2C_TIMEOUT_MS 100U

/* XSHUT 复位时序（与 ST demo reset_device 一致：拉低 2 ms → 拉高 2 ms） */
#define TOF_XSHUT_LOW_MS  2U
#define TOF_XSHUT_BOOT_MS 2U

/* 测距配置：MEDIUM 多目标中距 + 30 ms 测距周期（ST demo 默认配置，允许范围 16–500 ms） */
#define TOF_TIMING_BUDGET_MS 30U

static VL53L3CX_Object_t s_tof_object;
static bool s_tof_ready = false;

/* ST 平台层回调：WriteReg/ReadReg 的 data 前 2 字节为 16 位寄存器索引（大端），
   后面为数据；与 ST BSP 一致，直接转发到 hi2c2 的主机收发（索引写入后独立读） */
static int32_t tof_i2c_init(void)
{
    return (int32_t)VL53L3CX_OK; /* hi2c2 已由 MX_I2C2_Init 初始化并配置 400 kHz */
}

static int32_t tof_i2c_deinit(void)
{
    return (int32_t)VL53L3CX_OK;
}

static int32_t tof_i2c_write(uint16_t dev_addr, uint8_t *data, uint16_t length)
{
    if (HAL_I2C_Master_Transmit(&hi2c2, dev_addr, data, length, TOF_I2C_TIMEOUT_MS) != HAL_OK)
    {
        return (int32_t)VL53L3CX_ERROR;
    }
    return (int32_t)VL53L3CX_OK;
}

static int32_t tof_i2c_read(uint16_t dev_addr, uint8_t *data, uint16_t length)
{
    if (HAL_I2C_Master_Receive(&hi2c2, dev_addr, data, length, TOF_I2C_TIMEOUT_MS) != HAL_OK)
    {
        return (int32_t)VL53L3CX_ERROR;
    }
    return (int32_t)VL53L3CX_OK;
}

/* ULD 平台计时回调：返回毫秒节拍（主循环调用，SysTick 正常计时） */
static int32_t tof_get_tick(void)
{
    return (int32_t)HAL_GetTick();
}

/* XSHUT 硬件复位：上电复位后回到默认 I2C 地址 0x29（8 位写地址 0x52） */
static void tof_xshut_reset(void)
{
    HAL_GPIO_WritePin(TOF_XSHUT_PORT, TOF_XSHUT_PIN, GPIO_PIN_RESET);
    HAL_Delay(TOF_XSHUT_LOW_MS);
    HAL_GPIO_WritePin(TOF_XSHUT_PORT, TOF_XSHUT_PIN, GPIO_PIN_SET);
    HAL_Delay(TOF_XSHUT_BOOT_MS);
}

bool tof_init(void)
{
    VL53L3CX_IO_t io;
    VL53L3CX_ProfileConfig_t profile;
    uint32_t chip_id = 0U;

    s_tof_ready = false;
    memset(&s_tof_object, 0, sizeof(s_tof_object));

    tof_xshut_reset();

    io.Address = VL53L3CX_DEVICE_ADDRESS;
    io.Init = tof_i2c_init;
    io.DeInit = tof_i2c_deinit;
    io.WriteReg = tof_i2c_write;
    io.ReadReg = tof_i2c_read;
    io.GetTick = tof_get_tick;
    if (VL53L3CX_RegisterBusIO(&s_tof_object, &io) != VL53L3CX_OK) return false;

    /* 读 ID（0x010F，期望 0xEAAA）：与 ST demo 探测顺序一致，先确认探头在线 */
    if (VL53L3CX_ReadID(&s_tof_object, &chip_id) != VL53L3CX_OK) return false;
    if (chip_id != VL53L3CX_ID) return false;

    /* 等待启动完成 + DataInit + 反射 SPAD 标定（ULD 内部轮询，耗时约数百毫秒） */
    if (VL53L3CX_Init(&s_tof_object) != VL53L3CX_OK) return false;

    profile.RangingProfile = VL53L3CX_PROFILE_MEDIUM;
    profile.TimingBudget = TOF_TIMING_BUDGET_MS;
    profile.Frequency = 0U;     /* 连续测距间隔由 TimingBudget 决定 */
    profile.EnableAmbient = 0U; /* 不返回环境光/信号强度，减少运算 */
    profile.EnableSignal = 0U;
    if (VL53L3CX_ConfigProfile(&s_tof_object, &profile) != VL53L3CX_OK) return false;

    /* 异步连续模式：tof_read() 轮询数据就绪，未就绪立即返回，不阻塞主循环 */
    if (VL53L3CX_Start(&s_tof_object, VL53L3CX_MODE_ASYNC_CONTINUOUS) != VL53L3CX_OK) return false;

    s_tof_ready = true;
    return true;
}

bool tof_read(TofResult *result)
{
    VL53L3CX_Result_t raw;
    const VL53L3CX_TargetResult_t *zone;
    uint32_t i;
    uint32_t distance;
    int16_t best = 0;
    bool found = false;

    if (!s_tof_ready || (result == NULL)) return false;

    memset(&raw, 0, sizeof(raw));
    if (VL53L3CX_GetDistance(&s_tof_object, &raw) != VL53L3CX_OK) return false;

    /* 单区域多目标：选最近的有效目标（RangeStatus==0 且距离为正） */
    zone = &raw.ZoneResult[0];
    for (i = 0U; (i < zone->NumberOfTargets) && (i < VL53L3CX_NB_TARGET_PER_ZONE); i++)
    {
        distance = zone->Distance[i];
        if ((zone->Status[i] == (uint32_t)VL53LX_RANGESTATUS_RANGE_VALID) &&
            (distance > 0U) && (distance <= (uint32_t)INT16_MAX))
        {
            if (!found || ((int16_t)distance < best))
            {
                best = (int16_t)distance;
                found = true;
            }
        }
    }

    result->distance_mm = best;
    result->target_count = (uint8_t)((zone->NumberOfTargets > VL53L3CX_NB_TARGET_PER_ZONE)
                                         ? VL53L3CX_NB_TARGET_PER_ZONE
                                         : zone->NumberOfTargets);
    result->valid = found;
    return true;
}

bool tof_is_ready(void)
{
    return s_tof_ready;
}
