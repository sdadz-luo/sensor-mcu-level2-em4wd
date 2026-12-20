/**
  * @file    imu963ra.c
  * @brief   IMU963RA 六轴驱动（SPI2：PB12 软片选，7.5 MHz，Mode 0；不用磁力计/INT）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 片选与 SPI 帧格式：地址字节 bit7 为读写标志，低 7 位为寄存器地址 */
#define IMU963RA_CS_PORT       GPIOB
#define IMU963RA_CS_PIN        GPIO_PIN_12
#define IMU963RA_SPI_READ_FLAG 0x80U
#define IMU963RA_SPI_ADDR_MASK 0x7FU

/* 单次标志等待自旋上限：TIM6 中断内不能用 HAL_GetTick 超时；
   13 字节 @7.5 MHz 正常约 15 µs，超限返回 false */
#define IMU963RA_SPI_SPIN_LIMIT 20000UL

/* 初始化时序（沿用逐飞参考驱动） */
#define IMU963RA_POWER_UP_DELAY_MS 10U
#define IMU963RA_RESET_DELAY_MS    2U
#define IMU963RA_ID_RETRY_COUNT    5U
#define IMU963RA_ID_RETRY_DELAY_MS 10U

/* 陀螺零偏（dps）：由静止采集数据平均测得（10293 点，VOFA+ 通道 I3–I5），imu963ra_read 输出时扣除。
   加速度计与重力相关且控制未使用，不做零偏扣除 */
#define IMU963RA_GYRO_BIAS_X_DPS  0.169706f
#define IMU963RA_GYRO_BIAS_Y_DPS -0.310408f
#define IMU963RA_GYRO_BIAS_Z_DPS -0.229547f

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

/* 读取的寄存器配置值（与逐飞参考驱动一致；不加 INT 配置、不访问 sensor hub） */
#define IMU963RA_CFG_CTRL1_XL 0x3CU /* ODR=52 Hz，±8 g */
#define IMU963RA_CFG_CTRL2_G  0x5CU /* ODR=208 Hz，±2000 dps */
#define IMU963RA_CFG_CTRL3_C  0x44U /* BDU=1 + IF_INC=1（多字节地址自增） */
#define IMU963RA_CFG_CTRL4_C  0x02U /* lpf1_sel_g=1：陀螺输出经 LPF1 */
#define IMU963RA_CFG_CTRL5_C  0x00U
#define IMU963RA_CFG_CTRL6_C  0x00U
#define IMU963RA_CFG_CTRL7_G  0x00U
#define IMU963RA_CFG_CTRL9_XL 0x02U /* i3c_disable=1（逐飞 0x01 在 LSM6DSR 为保留位） */

/* LSB 换算：±8 g 为 0.244 mg/LSB；±2000 dps 为 70 mdps/LSB */
#define IMU963RA_ACC_LSB_PER_G    4098.0f
#define IMU963RA_GYRO_LSB_PER_DPS 14.3f

/* 突发布局：前 6 字节陀螺，后 6 字节加速度，小端 16 位 */
#define IMU963RA_RAW_BYTES        12U
#define IMU963RA_ACC_OFFSET_BYTES 6U
#define IMU963RA_SPI_MAX_BYTES    (1U + IMU963RA_RAW_BYTES)

/* 初始化成功标记（初始化后只读）与陀螺零偏常量表 */
static bool s_imu963ra_ready = false;
static const float s_gyro_bias_dps[3] = {
    IMU963RA_GYRO_BIAS_X_DPS, IMU963RA_GYRO_BIAS_Y_DPS, IMU963RA_GYRO_BIAS_Z_DPS};

/* 有界自旋等待 SPI2 状态标志 */
static bool imu963ra_spi_wait_flag(uint32_t flag)
{
    uint32_t guard = IMU963RA_SPI_SPIN_LIMIT;

    while ((hspi2.Instance->SR & flag) == 0U)
    {
        if (--guard == 0U) return false;
    }
    return true;
}

/* SPI2 全双工有界轮询收发：写 TSIZE → 使能/CSTART → 逐字节 TXP/RXP → EOT；
   不依赖 SysTick 超时，完成或异常后清标志并关闭 SPE */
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

/* 写单个寄存器（bit7=0）；CS 包住整帧 */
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

/* 连续读寄存器（bit7=1）：单帧内地址字节 + 数据，依赖 IF_INC 地址自增 */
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

/* 传感器输出为小端补码 */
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

    /* 软复位清残留状态 */
    if (!imu963ra_write_reg(IMU963RA_REG_CTRL3_C, IMU963RA_CMD_SOFT_RESET)) return false;
    HAL_Delay(IMU963RA_RESET_DELAY_MS);

    /* 有限重试读 WHO_AM_I：无模块时不长时间阻塞 */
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

    /* 配置六轴：INT 未接不配置，磁力计不使用 */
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

    /* 一次 12 字节突发取回六轴（陀螺在前、加速度在后），保证同一采样时刻 */
    if (!imu963ra_read_regs(IMU963RA_REG_OUTX_L_G, raw, IMU963RA_RAW_BYTES)) return false;

    for (i = 0U; i < 3U; i++)
    {
        gyro_dps[i] = (float)imu963ra_unpack_le16(&raw[i * 2U]) / IMU963RA_GYRO_LSB_PER_DPS -
                      s_gyro_bias_dps[i];
        acc_g[i] = (float)imu963ra_unpack_le16(&raw[IMU963RA_ACC_OFFSET_BYTES + i * 2U]) /
                   IMU963RA_ACC_LSB_PER_G;
    }
    return true;
}

bool imu963ra_is_ready(void)
{
    return s_imu963ra_ready;
}
