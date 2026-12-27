/**
  * @file    nrf24.c
  * @brief   NRF24L01+ 遥控接收驱动（SPI3：PC10/PC11/PC12，7.5 MHz；CSN=PA15、CE=PB0）
  *          SPI 传输用寄存器级轮询实现并严格控制 CSN/SCK 顺序，只在主循环调用
  * @author  sdadz-luo
  */

#include "headline.h"

/* 片选与使能引脚（CubeMX 已配推挽输出：CSN 初始 High、CE 初始 Low） */
#define NRF24_CSN_PORT GPIOA
#define NRF24_CSN_PIN  GPIO_PIN_15
#define NRF24_CE_PORT  GPIOB
#define NRF24_CE_PIN   GPIO_PIN_0

/* 单帧最长 1+32 字节，@7.5 MHz 约 44 µs；寄存器级轮询等待上限覆盖异常 */
#define NRF24_SPI_SPIN_LIMIT 200000UL

/* 上电复位与退出 Power Down 时序（NRF24L01+ 手册：tPOR 10.3 ms、Tpd2stby ≤1.5 ms） */
#define NRF24_POWER_ON_DELAY_MS 50U
#define NRF24_STANDBY_DELAY_MS  2U

/* SPI 命令字 */
#define NRF24_CMD_R_REGISTER    0x00U
#define NRF24_CMD_W_REGISTER    0x20U
#define NRF24_CMD_R_RX_PAYLOAD  0x61U
#define NRF24_CMD_W_ACK_PAYLOAD 0xA8U /* | pipe 号：写 ACK payload 到 TX FIFO（Pipe0 = 0xA8） */
#define NRF24_CMD_FLUSH_TX      0xE1U
#define NRF24_CMD_FLUSH_RX      0xE2U
#define NRF24_CMD_NOP           0xFFU

/* 寄存器地址 */
#define NRF24_REG_CONFIG    0x00U
#define NRF24_REG_EN_AA     0x01U
#define NRF24_REG_EN_RXADDR 0x02U
#define NRF24_REG_SETUP_AW  0x03U
#define NRF24_REG_SETUP_RETR 0x04U
#define NRF24_REG_RF_CH     0x05U
#define NRF24_REG_RF_SETUP  0x06U
#define NRF24_REG_STATUS    0x07U
#define NRF24_REG_RX_ADDR_P0 0x0AU
#define NRF24_REG_TX_ADDR   0x10U
#define NRF24_REG_RX_PW_P0  0x11U
#define NRF24_REG_DYNPD     0x1CU
#define NRF24_REG_FEATURE   0x1DU

/* 关键位与配置值 */
#define NRF24_STATUS_RX_DR 0x40U /* 接收数据就绪，写 1 清零 */
#define NRF24_CONFIG_PRX   0x0FU /* EN_CRC + 2 字节 CRC + PWR_UP + PRIM_RX */
#define NRF24_RF_SETUP_1MBPS_0DBM 0x06U /* RF_DR_LOW=0、RF_DR_HIGH=0、RF_PWR=11 */
#define NRF24_SETUP_AW_5BYTES 0x03U
#define NRF24_STATUS_CLEAR_ALL 0x70U /* RX_DR | TX_DS | MAX_RT 写 1 清零 */
#define NRF24_FEATURE_EN_ACK_PAY 0x02U /* FEATURE bit1：允许 ACK payload */
#define NRF24_MAX_FRAME_BYTES (1U + NRF24_PAYLOAD_SIZE)

static const uint8_t s_nrf24_address[NRF24_ADDRESS_WIDTH] = NRF24_RX_ADDRESS;
static bool s_nrf24_ready = false;

/* 有界自旋等待 SPI3 状态标志 */
static bool nrf24_spi_wait_flag(uint32_t flag)
{
    uint32_t guard = NRF24_SPI_SPIN_LIMIT;

    while ((hspi3.Instance->SR & flag) == 0U)
    {
        if (--guard == 0U)
        {
            return false;
        }
    }
    return true;
}

/* SPI3 单帧全双工收发（7.5 MHz，Mode 0）：内部管理 CSN 与 SPI 使能顺序。
   核心板 PC10 有 10 kΩ 上拉，SPI 关闭时 SCK 会被拉高；若在 CSN 已低时使能/关闭 SPI，
   SCK 会在 CSN 低期间多出边沿，导致 NRF24 移位错位。这里先使能 SPI（SCK 已被驱动为低）
   再拉低 CSN，传输完成先拉高 CSN 再关闭 SPI */
static bool nrf24_spi_transfer(const uint8_t *tx, uint8_t *rx, uint16_t length)
{
    uint16_t index = 0U;
    bool ok = true;

    __HAL_SPI_DISABLE(&hspi3);
    MODIFY_REG(hspi3.Instance->CR2, SPI_CR2_TSIZE, length);
    __HAL_SPI_ENABLE(&hspi3);
    __NOP();
    __NOP();
    HAL_GPIO_WritePin(NRF24_CSN_PORT, NRF24_CSN_PIN, GPIO_PIN_RESET);
    SET_BIT(hspi3.Instance->CR1, SPI_CR1_CSTART);

    while (index < length)
    {
        if (!nrf24_spi_wait_flag(SPI_FLAG_TXP))
        {
            ok = false;
            break;
        }
        *((__IO uint8_t *)&hspi3.Instance->TXDR) = tx[index];

        if (!nrf24_spi_wait_flag(SPI_FLAG_RXP))
        {
            ok = false;
            break;
        }
        rx[index] = *((__IO uint8_t *)&hspi3.Instance->RXDR);
        index++;
    }

    if (ok && !nrf24_spi_wait_flag(SPI_FLAG_EOT))
    {
        ok = false;
    }
    if (ok && ((hspi3.Instance->SR &
                (SPI_FLAG_UDR | SPI_FLAG_OVR | SPI_FLAG_MODF | SPI_FLAG_FRE)) != 0U))
    {
        ok = false;
    }

    HAL_GPIO_WritePin(NRF24_CSN_PORT, NRF24_CSN_PIN, GPIO_PIN_SET);
    __HAL_SPI_CLEAR_EOTFLAG(&hspi3);
    __HAL_SPI_CLEAR_TXTFFLAG(&hspi3);
    __HAL_SPI_CLEAR_UDRFLAG(&hspi3);
    __HAL_SPI_CLEAR_OVRFLAG(&hspi3);
    __HAL_SPI_CLEAR_MODFFLAG(&hspi3);
    __HAL_SPI_CLEAR_FREFLAG(&hspi3);
    __HAL_SPI_DISABLE(&hspi3);
    return ok;
}

/* 帧格式：命令字节 + length 个数据字节；tx_data 为 NULL 时发 NOP 以产生读时钟，
   rx_data 为 NULL 时不回传数据；rx[0] 为命令期间返回的 STATUS 字节，这里不使用 */
static bool nrf24_execute(uint8_t command, const uint8_t *tx_data,
                          uint8_t *rx_data, uint16_t length)
{
    uint8_t tx[NRF24_MAX_FRAME_BYTES];
    uint8_t rx[NRF24_MAX_FRAME_BYTES];
    uint16_t i;
    bool ok;

    tx[0] = command;
    for (i = 0U; i < length; i++)
    {
        if (tx_data != NULL)
        {
            tx[1U + i] = tx_data[i];
        }
        else
        {
            tx[1U + i] = NRF24_CMD_NOP;
        }
    }

    ok = nrf24_spi_transfer(tx, rx, (uint16_t)(1U + length));

    if (ok && (rx_data != NULL))
    {
        memcpy(rx_data, &rx[1], length);
    }
    return ok;
}

/* 读单字节寄存器（R_REGISTER | 地址） */
static bool nrf24_read_reg(uint8_t reg, uint8_t *value)
{
    return nrf24_execute((uint8_t)(NRF24_CMD_R_REGISTER | reg), NULL, value, 1U);
}

/* 写单字节寄存器（W_REGISTER | 地址） */
static bool nrf24_write_reg(uint8_t reg, uint8_t value)
{
    return nrf24_execute((uint8_t)(NRF24_CMD_W_REGISTER | reg), &value, NULL, 1U);
}

/* 连续写寄存器（地址自增：5 字节地址 / 状态清除等） */
static bool nrf24_write_regs(uint8_t reg, const uint8_t *data, uint16_t length)
{
    return nrf24_execute((uint8_t)(NRF24_CMD_W_REGISTER | reg), data, NULL, length);
}

/* NOP 命令期间返回 STATUS 寄存器 */
static bool nrf24_read_status(uint8_t *status)
{
    uint8_t tx = NRF24_CMD_NOP;
    uint8_t rx = 0U;
    bool ok;

    ok = nrf24_spi_transfer(&tx, &rx, 1U);

    if (ok) *status = rx;
    return ok;
}

bool nrf24_init(void)
{
    uint8_t readback = 0U;

    s_nrf24_ready = false;

    HAL_GPIO_WritePin(NRF24_CSN_PORT, NRF24_CSN_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(NRF24_CE_PORT, NRF24_CE_PIN, GPIO_PIN_RESET);
    HAL_Delay(NRF24_POWER_ON_DELAY_MS);

    /* 探测：写 RF_CH 再回读；模块未接时 MISO 悬空，回读不一致直接判失败 */
    if (!nrf24_write_reg(NRF24_REG_RF_CH, NRF24_RF_CHANNEL)) return false;
    if (!nrf24_read_reg(NRF24_REG_RF_CH, &readback)) return false;
    if (readback != NRF24_RF_CHANNEL) return false;

    /* Power Down 下配置；地址写入顺序即空中 LSB→MSB，收发双方一致即可 */
    if (!nrf24_write_reg(NRF24_REG_CONFIG, 0x00U)) return false;
    if (!nrf24_write_reg(NRF24_REG_EN_AA, 0x01U)) return false;      /* Pipe0 自动应答 */
    if (!nrf24_write_reg(NRF24_REG_EN_RXADDR, 0x01U)) return false;  /* 仅使能 Pipe0 */
    if (!nrf24_write_reg(NRF24_REG_SETUP_AW, NRF24_SETUP_AW_5BYTES)) return false;
    if (!nrf24_write_reg(NRF24_REG_SETUP_RETR, 0x00U)) return false;
    if (!nrf24_write_reg(NRF24_REG_RF_SETUP, NRF24_RF_SETUP_1MBPS_0DBM)) return false;
    if (!nrf24_write_regs(NRF24_REG_RX_ADDR_P0, s_nrf24_address, NRF24_ADDRESS_WIDTH)) return false;
    if (!nrf24_write_regs(NRF24_REG_TX_ADDR, s_nrf24_address, NRF24_ADDRESS_WIDTH)) return false;
    if (!nrf24_write_reg(NRF24_REG_RX_PW_P0, NRF24_PAYLOAD_SIZE)) return false;
    if (!nrf24_write_reg(NRF24_REG_DYNPD, 0x00U)) return false;      /* 静态负载 */
    if (!nrf24_write_reg(NRF24_REG_FEATURE, NRF24_FEATURE_EN_ACK_PAY)) return false;
    if (!nrf24_execute(NRF24_CMD_FLUSH_RX, NULL, NULL, 0U)) return false;
    if (!nrf24_execute(NRF24_CMD_FLUSH_TX, NULL, NULL, 0U)) return false;

    /* 清标志后上电进接收（PRX），CE 拉高开始监听 */
    if (!nrf24_write_reg(NRF24_REG_STATUS, NRF24_STATUS_CLEAR_ALL)) return false;
    if (!nrf24_write_reg(NRF24_REG_CONFIG, NRF24_CONFIG_PRX)) return false;
    HAL_Delay(NRF24_STANDBY_DELAY_MS);
    HAL_GPIO_WritePin(NRF24_CE_PORT, NRF24_CE_PIN, GPIO_PIN_SET);

    s_nrf24_ready = true;
    return true;
}

bool nrf24_data_ready(void)
{
    uint8_t status = 0U;

    if (!s_nrf24_ready) return false;
    if (!nrf24_read_status(&status)) return false;
    return (status & NRF24_STATUS_RX_DR) != 0U;
}

bool nrf24_read_payload(uint8_t payload[NRF24_PAYLOAD_SIZE])
{
    uint8_t buffer[NRF24_PAYLOAD_SIZE];

    if (!s_nrf24_ready) return false;
    if (!nrf24_data_ready()) return false;

    if (!nrf24_execute(NRF24_CMD_R_RX_PAYLOAD, NULL, buffer, NRF24_PAYLOAD_SIZE))
    {
        return false;
    }
    memcpy(payload, buffer, NRF24_PAYLOAD_SIZE);

    /* STATUS 位写 1 清零 RX_DR，允许下一帧写入 FIFO */
    if (!nrf24_write_reg(NRF24_REG_STATUS, NRF24_STATUS_RX_DR)) return false;
    return true;
}

void nrf24_flush_rx(void)
{
    if (!s_nrf24_ready) return;

    (void)nrf24_execute(NRF24_CMD_FLUSH_RX, NULL, NULL, 0U);
    (void)nrf24_write_reg(NRF24_REG_STATUS, NRF24_STATUS_RX_DR);
}

bool nrf24_load_ack_payload(const uint8_t payload[NRF24_PAYLOAD_SIZE])
{
    if (!s_nrf24_ready) return false;

    /* 清掉尚未被 ACK 取走的旧载荷，保证下一次自动应答带最新遥测 */
    if (!nrf24_execute(NRF24_CMD_FLUSH_TX, NULL, NULL, 0U)) return false;
    return nrf24_execute(NRF24_CMD_W_ACK_PAYLOAD, payload, NULL, NRF24_PAYLOAD_SIZE);
}

bool nrf24_is_ready(void)
{
    return s_nrf24_ready;
}
