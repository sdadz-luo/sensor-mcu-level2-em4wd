/**
  * @file    imu963ra.c
  * @brief   IMU963RA 六轴驱动（SPI2：PB12 软件片选，7.5 MHz，Mode 0）：
  *          只移植陀螺仪 + 加速度计；寄存器配置沿用逐飞 zf_device_imu963ra
  *          默认值，按 ST 官方 LSM6DSR 寄存器定义修正注释与 CTRL9_XL
  * @author  sdadz-luo
  */

#include "headline.h"

/* 片选引脚（CubeMX 已配为推挽输出、初始高） */
#define IMU963RA_CS_PORT GPIOB
#define IMU963RA_CS_PIN  GPIO_PIN_12

/* SPI 帧格式：地址字节 bit7 为读写标志（1 读 0 写），低 7 位为寄存器地址 */
#define IMU963RA_SPI_READ_FLAG 0x80U
#define IMU963RA_SPI_ADDR_MASK 0x7FU

/* 单次 SPI 等待自旋上限（循环次数）：13 字节突发在 7.5 MHz 下约 15 µs，正常远低于该上限；
   用固定自旋代替 HAL_GetTick 超时，TIM6 中断（SysTick 不推进）内调用也不会死等 */
#define IMU963RA_SPI_SPIN_LIMIT 20000UL

/* 初始化时序（沿用逐飞参考驱动） */
#define IMU963RA_POWER_UP_DELAY_MS 10U /* 上电后等待内部电路启动 */
#define IMU963RA_RESET_DELAY_MS    2U  /* 软复位后等待寄存器恢复默认 */
#define IMU963RA_ID_RETRY_COUNT    5U  /* WHO_AM_I 失败重试次数：未插模块时最多阻塞约 50 ms */
#define IMU963RA_ID_RETRY_DELAY_MS 10U /* 每次重试间隔 */

/* 寄存器地址（LSM6DSR / IMU963RA，与逐飞参考驱动一致） */
#define IMU963RA_REG_WHO_AM_I 0x0FU
#define IMU963RA_REG_CTRL1_XL 0x10U
#define IMU963RA_REG_CTRL2_G  0x11U
#define IMU963RA_REG_CTRL3_C  0x12U
#define IMU963RA_REG_CTRL4_C  0x13U
#define IMU963RA_REG_CTRL5_C  0x14U
#define IMU963RA_REG_CTRL6_C  0x15U
#define IMU963RA_REG_CTRL7_G  0x16U
#define IMU963RA_REG_CTRL9_XL 0x18U
#define IMU963RA_REG_OUTX_L_G 0x22U /* 陀螺 X/Y/Z（0x22–0x27）+ 加速度 X/Y/Z（0x28–0x2D）连续 12 字节 */

/* WHO_AM_I 期望值：LSM6DSR 为 0x6B（逐飞驱动校验值），兼容 LSM6DSO 的 0x6C */
#define IMU963RA_WHO_AM_I_LSM6DSR 0x6BU
#define IMU963RA_WHO_AM_I_LSM6DSO 0x6CU

/* 软复位命令：CTRL3_C.bit0 sw_reset */
#define IMU963RA_CMD_SOFT_RESET 0x01U

/* 六轴初始化配置值（与逐飞参考驱动一致，跳过 INT1_CTRL 与磁力计 sensor hub 配置） */
#define IMU963RA_CFG_CTRL1_XL 0x3CU /* ODR=52 Hz，量程 ±8 g */
#define IMU963RA_CFG_CTRL2_G  0x5CU /* ODR=208 Hz，量程 ±2000 dps */
#define IMU963RA_CFG_CTRL3_C  0x44U /* BDU=1（高低字节属同一采样）+ IF_INC=1（多字节地址自增） */
#define IMU963RA_CFG_CTRL4_C  0x02U /* lpf1_sel_g=1：陀螺仪输出经 LPF1 */
#define IMU963RA_CFG_CTRL5_C  0x00U /* 默认舍入模式，不自检、不开 ULP */
#define IMU963RA_CFG_CTRL6_C  0x00U /* 加速度计高性能模式，关闭测试与去偏配置 */
#define IMU963RA_CFG_CTRL7_G  0x00U /* 陀螺仪高性能模式，关闭高通滤波 */
#define IMU963RA_CFG_CTRL9_XL 0x02U /* i3c_disable=1（逐飞写 0x01，在 LSM6DSR 为保留位） */

/* 量程换算系数（LSB / 物理单位）：±8 g 为 0.244 mg/LSB，±2000 dps 为 70 mdps/LSB */
#define IMU963RA_ACC_LSB_PER_G    4098.0f
#define IMU963RA_GYRO_LSB_PER_DPS 14.3f

/* 突发读取布局：前 6 字节陀螺，后 6 字节加速度，每次 2 字节小端 */
#define IMU963RA_RAW_BYTES        12U
#define IMU963RA_ACC_OFFSET_BYTES 6U
/* 单次 SPI 传输最大长度：地址字节 + 12 字节数据 */
#define IMU963RA_SPI_MAX_BYTES (1U + IMU963RA_RAW_BYTES)

/* 模块是否已初始化成功：写于初始化阶段（TIM6 启动前），此后只读 */
static bool s_imu963ra_ready = false;

/* 有界自旋等待 SPI2 状态标志：置位返回 true，超过自旋上限返回 false */
static bool imu963ra_spi_wait_flag(uint32_t flag)
{
    uint32_t guard = IMU963RA_SPI_SPIN_LIMIT;

    while ((hspi2.Instance->SR & flag) == 0U)
    {
        if (--guard == 0U) return false;
    }
    return true;
}

/* SPI2 全双工有界轮询收发：写 TSIZE → 使能并 CSTART → 逐字节等 TXP/RXP → 等 EOT；
   不依赖 HAL_SPI 的 SysTick 超时（TIM6 中断内 SysTick 不推进），异常清标志并关闭 SPI 后返回 false */
static bool imu963ra_spi_transfer(const uint8_t *tx, uint8_t *rx, uint16_t length)
{
    uint16_t tx_index = 0U;
    uint16_t rx_index = 0U;
    bool ok = true;

    MODIFY_REG(hspi2.Instance->CR2, SPI_CR2_TSIZE, length);
    __HAL_SPI_ENABLE(&hspi2);
    SET_BIT(hspi2.Instance->CR1, SPI_CR1_CSTART);

    while (rx_index < length)
    {
        if ((tx_index < length) && imu963ra_spi_wait_flag(SPI_FLAG_TXP))
        {
            *((__IO uint8_t *)&hspi2.Instance->TXDR) = tx[tx_index];
            tx_index++;
        }
        else
        {
            ok = false;
            break;
        }

        if (imu963ra_spi_wait_flag(SPI_FLAG_RXP))
        {
            rx[rx_index] = *((__IO uint8_t *)&hspi2.Instance->RXDR);
            rx_index++;
        }
        else
        {
            ok = false;
            break;
        }
    }

    if (ok && !imu963ra_spi_wait_flag(SPI_FLAG_EOT)) ok = false;
    if (ok && ((hspi2.Instance->SR &
                (SPI_FLAG_UDR | SPI_FLAG_OVR | SPI_FLAG_MODF | SPI_FLAG_FRE)) != 0U))
    {
        ok = false;
    }

    __HAL_SPI_CLEAR_EOTFLAG(&hspi2);
    __HAL_SPI_CLEAR_TXTFFLAG(&hspi2);
    __HAL_SPI_CLEAR_UDRFLAG(&hspi2);
    __HAL_SPI_CLEAR_OVRFLAG(&hspi2);
    __HAL_SPI_CLEAR_MODFFLAG(&hspi2);
    __HAL_SPI_CLEAR_FREFLAG(&hspi2);
    __HAL_SPI_DISABLE(&hspi2);
    return ok;
}

/* 写单个寄存器：CS 低电平包住整帧，无论传输成败都恢复高电平 */
static bool imu963ra_write_reg(uint8_t reg, uint8_t value)
{
    uint8_t tx[2];
    uint8_t rx[2];
    bool ok;

    tx[0] = (uint8_t)(reg & IMU963RA_SPI_ADDR_MASK); /* bit7=0：写 */
    tx[1] = value;

    HAL_GPIO_WritePin(IMU963RA_CS_PORT, IMU963RA_CS_PIN, GPIO_PIN_RESET);
    ok = imu963ra_spi_transfer(tx, rx, 2U);
    HAL_GPIO_WritePin(IMU963RA_CS_PORT, IMU963RA_CS_PIN, GPIO_PIN_SET);

    return ok;
}

/* 连续读寄存器：单帧内完成地址字节 + 数据字节，依赖 CTRL3_C.IF_INC=1 地址自增 */
static bool imu963ra_read_regs(uint8_t reg, uint8_t *data, uint16_t length)
{
    uint8_t tx[IMU963RA_SPI_MAX_BYTES] = {0}; /* 地址字节之后的 0 仅用于产生读时钟 */
    uint8_t rx[IMU963RA_SPI_MAX_BYTES] = {0};
    bool ok;

    tx[0] = (uint8_t)(reg | IMU963RA_SPI_READ_FLAG); /* bit7=1：读 */

    HAL_GPIO_WritePin(IMU963RA_CS_PORT, IMU963RA_CS_PIN, GPIO_PIN_RESET);
    ok = imu963ra_spi_transfer(tx, rx, (uint16_t)(1U + length));
    HAL_GPIO_WritePin(IMU963RA_CS_PORT, IMU963RA_CS_PIN, GPIO_PIN_SET);

    if (!ok) return false;

    memcpy(data, &rx[1], length);
    return true;
}

/* 传感器输出为小端补码（低字节在前） */
static int16_t imu963ra_unpack_le16(const uint8_t *bytes)
{
    return (int16_t)(((uint16_t)bytes[1] << 8) | (uint16_t)bytes[0]);
}

bool imu963ra_init(void)
{
    uint8_t who_am_i = 0U;
    uint8_t attempt;
    bool id_ok = false;

    s_imu963ra_ready = false;

    HAL_Delay(IMU963RA_POWER_UP_DELAY_MS);

    /* 先软复位：清除上次运行残留的寄存器状态，不依赖上电默认值 */
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL3_C, IMU963RA_CMD_SOFT_RESET)) return false;
    HAL_Delay(IMU963RA_RESET_DELAY_MS);

    /* 有限重试读取芯片 ID：器件复位后需短暂启动，同时避免无模块时长时间阻塞 */
    for (attempt = 0U; attempt < IMU963RA_ID_RETRY_COUNT; attempt++)
    {
        if (imu963ra_read_regs(IMU963RA_REG_WHO_AM_I, &who_am_i, 1U) &&
            ((who_am_i == IMU963RA_WHO_AM_I_LSM6DSR) || (who_am_i == IMU963RA_WHO_AM_I_LSM6DSO)))
        {
            id_ok = true;
            break;
        }
        HAL_Delay(IMU963RA_ID_RETRY_DELAY_MS);
    }
    if (!id_ok) return false;

    /* 六轴配置：主板 IMU INT 未接，不配置 INT1_CTRL；磁力计不使用，不访问 sensor hub */
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL1_XL, IMU963RA_CFG_CTRL1_XL)) return false;
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL2_G, IMU963RA_CFG_CTRL2_G)) return false;
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL3_C, IMU963RA_CFG_CTRL3_C)) return false;
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL4_C, IMU963RA_CFG_CTRL4_C)) return false;
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL5_C, IMU963RA_CFG_CTRL5_C)) return false;
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL6_C, IMU963RA_CFG_CTRL6_C)) return false;
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL7_G, IMU963RA_CFG_CTRL7_G)) return false;
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL9_XL, IMU963RA_CFG_CTRL9_XL)) return false;

    s_imu963ra_ready = true;
    return true;
}

bool imu963ra_read(float acc_g[3], float gyro_dps[3])
{
    uint8_t raw[IMU963RA_RAW_BYTES];
    uint8_t i;

    if (!s_imu963ra_ready) return false;

    /* 一次突发读完陀螺与加速度：两帧属于同一采样时刻，避免拆成两次传输产生时间差 */
    if (!imu963ra_read_regs(IMU963RA_REG_OUTX_L_G, raw, IMU963RA_RAW_BYTES)) return false;

    for (i = 0U; i < 3U; i++)
    {
        gyro_dps[i] = (float)imu963ra_unpack_le16(&raw[i * 2U]) / IMU963RA_GYRO_LSB_PER_DPS;
        acc_g[i] = (float)imu963ra_unpack_le16(&raw[IMU963RA_ACC_OFFSET_BYTES + i * 2U]) /
                   IMU963RA_ACC_LSB_PER_G;
    }
    return true;
}

bool imu963ra_is_ready(void)
{
    return s_imu963ra_ready;
}
