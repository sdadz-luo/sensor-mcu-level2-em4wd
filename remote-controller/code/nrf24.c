/**
  * @file    nrf24.c
  * @brief   NRF24L01+ 遥控发射驱动（PTX + ACK payload 读取）
  *          引脚：SPI2（PB13/PB14/PB15，9 MHz）、CE=PB11、CSN=PB12
  *          HAL SPI 阻塞接口依赖 SysTick 超时，只在主循环调用
  * @author  sdadz-luo
  */

#include "headline.h"

/* 片选与使能引脚（CubeMX 已配推挽输出：CE 初始 Low、CSN 初始 High） */
#define NRF24_CE_PORT  GPIOB
#define NRF24_CE_PIN   GPIO_PIN_11
#define NRF24_CSN_PORT GPIOB
#define NRF24_CSN_PIN  GPIO_PIN_12

/* 单帧最长 1+32 字节，@9 MHz 约 30 µs；10 ms 超时覆盖异常 */
#define NRF24_SPI_TIMEOUT_MS 10U

/* 上电复位与退出 Power Down 时序（NRF24L01+ 手册：tPOR 10.3 ms、Tpd2stby ≤1.5 ms） */
#define NRF24_POWER_ON_DELAY_MS 50U
#define NRF24_STANDBY_DELAY_MS  2U

/* CE 拉高后保持 >10 µs 触发发送：72 MHz 下 200 次空循环约 20 µs 以上 */
#define NRF24_CE_SPIN_COUNT 200U

/* 等待 TX_DS/MAX_RT 上限：ARC=3 重发 3 次，含重发总时长约 2.5 ms，5 ms 覆盖异常 */
#define NRF24_TX_TIMEOUT_MS 5U

/* SPI 命令字 */
#define NRF24_CMD_R_REGISTER   0x00U
#define NRF24_CMD_W_REGISTER   0x20U
#define NRF24_CMD_R_RX_PAYLOAD 0x61U
#define NRF24_CMD_W_TX_PAYLOAD 0xA0U
#define NRF24_CMD_FLUSH_TX     0xE1U
#define NRF24_CMD_FLUSH_RX     0xE2U
#define NRF24_CMD_NOP          0xFFU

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

/* 关键位与配置值（与车端接收端一致，CONFIG 仅 PRIM_RX 不同） */
#define NRF24_CONFIG_PTX            0x0EU /* EN_CRC + 2 字节 CRC + PWR_UP + PTX(PRIM_RX=0) */
#define NRF24_RF_SETUP_1MBPS_0DBM   0x06U /* 1 Mbps、0 dBm（PA/LNA 增益由 AT2401C 提供） */
#define NRF24_SETUP_AW_5BYTES       0x03U
#define NRF24_SETUP_RETR_ARC3_ARD0  0x03U /* 自动重发 3 次、重发间隔 250 µs */
#define NRF24_RX_PW_P0_32BYTES      0x20U /* 32 字节静态负载（RX_PW_P0=NRF24_PAYLOAD_SIZE） */

#define NRF24_STATUS_RX_DR      0x40U /* 接收数据就绪（ACK payload 到达），写 1 清零 */
#define NRF24_STATUS_TX_DS      0x20U /* 数据发送成功（收到 ACK），写 1 清零 */
#define NRF24_STATUS_MAX_RT     0x10U /* 重发次数用完（未收到 ACK），写 1 清零 */
#define NRF24_STATUS_CLEAR_ALL  0x70U /* RX_DR | TX_DS | MAX_RT 写 1 清零 */
#define NRF24_STATUS_FIFO_CLEAR (NRF24_STATUS_TX_DS | NRF24_STATUS_MAX_RT)

#define NRF24_MAX_FRAME_BYTES (1U + NRF24_PAYLOAD_SIZE)

static const uint8_t s_nrf24_address[NRF24_ADDRESS_WIDTH] = NRF24_TX_ADDRESS;
static bool s_nrf24_ready = false;

/* SPI2 单帧全双工收发（CSN 由调用方控制）；HAL 阻塞接口超时 10 ms */
static bool nrf24_spi_transfer(const uint8_t *tx, uint8_t *rx, uint16_t length)
{
    return HAL_SPI_TransmitReceive(&hspi2, (uint8_t *)tx, rx, length,
                                   NRF24_SPI_TIMEOUT_MS) == HAL_OK;
}

/* 帧格式：命令字节 + length 个数据字节；tx_data 为 NULL 时发 NOP 产生读时钟；
   rx_data 非 NULL 时回传 length 个数据字节（不含命令期间的 STATUS 字节） */
static bool nrf24_execute(uint8_t command, const uint8_t *tx_data,
                          uint8_t *rx_data, uint16_t length)
{
    uint8_t tx[NRF24_MAX_FRAME_BYTES];
    uint8_t rx[NRF24_MAX_FRAME_BYTES];
    uint16_t i;
    bool ok;

    if (length > NRF24_PAYLOAD_SIZE) return false;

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
    memset(rx, 0, sizeof(rx));

    HAL_GPIO_WritePin(NRF24_CSN_PORT, NRF24_CSN_PIN, GPIO_PIN_RESET);
    ok = nrf24_spi_transfer(tx, rx, (uint16_t)(1U + length));
    HAL_GPIO_WritePin(NRF24_CSN_PORT, NRF24_CSN_PIN, GPIO_PIN_SET);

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

/* 连续写寄存器（地址自增：5 字节地址） */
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

    HAL_GPIO_WritePin(NRF24_CSN_PORT, NRF24_CSN_PIN, GPIO_PIN_RESET);
    ok = nrf24_spi_transfer(&tx, &rx, 1U);
    HAL_GPIO_WritePin(NRF24_CSN_PORT, NRF24_CSN_PIN, GPIO_PIN_SET);

    if (ok) *status = rx;
    return ok;
}

/* CE 拉高后的保持时间：>10 µs 才能可靠触发发送 */
static void nrf24_keep_ce_high(void)
{
    volatile uint32_t i;

    for (i = 0U; i < NRF24_CE_SPIN_COUNT; i++)
    {
        __NOP();
    }
}

bool nrf24_init(void)
{
    uint8_t readback = 0U;

    s_nrf24_ready = false;

    HAL_GPIO_WritePin(NRF24_CE_PORT, NRF24_CE_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(NRF24_CSN_PORT, NRF24_CSN_PIN, GPIO_PIN_SET);
    HAL_Delay(NRF24_POWER_ON_DELAY_MS);

    /* 探测：写 RF_CH 再回读；模块未接时 MISO 悬空，回读不一致直接判失败 */
    if (!nrf24_write_reg(NRF24_REG_RF_CH, NRF24_RF_CHANNEL)) return false;
    if (!nrf24_read_reg(NRF24_REG_RF_CH, &readback)) return false;
    if (readback != NRF24_RF_CHANNEL) return false;

    /* Power Down 下配置；地址写入顺序即空中 LSB→MSB，与车端接收端一致 */
    if (!nrf24_write_reg(NRF24_REG_CONFIG, 0x00U)) return false;
    if (!nrf24_write_reg(NRF24_REG_EN_AA, 0x01U)) return false;       /* Pipe0 自动应答 */
    if (!nrf24_write_reg(NRF24_REG_EN_RXADDR, 0x01U)) return false;   /* 仅使能 Pipe0 */
    if (!nrf24_write_reg(NRF24_REG_SETUP_AW, NRF24_SETUP_AW_5BYTES)) return false;
    if (!nrf24_write_reg(NRF24_REG_SETUP_RETR, NRF24_SETUP_RETR_ARC3_ARD0)) return false;
    if (!nrf24_write_reg(NRF24_REG_RF_SETUP, NRF24_RF_SETUP_1MBPS_0DBM)) return false;
    if (!nrf24_write_regs(NRF24_REG_RX_ADDR_P0, s_nrf24_address, NRF24_ADDRESS_WIDTH)) return false;
    if (!nrf24_write_regs(NRF24_REG_TX_ADDR, s_nrf24_address, NRF24_ADDRESS_WIDTH)) return false;
    if (!nrf24_write_reg(NRF24_REG_RX_PW_P0, NRF24_RX_PW_P0_32BYTES)) return false;
    if (!nrf24_write_reg(NRF24_REG_DYNPD, 0x00U)) return false;       /* 静态负载 */
    if (!nrf24_write_reg(NRF24_REG_FEATURE, 0x00U)) return false;
    if (!nrf24_execute(NRF24_CMD_FLUSH_TX, NULL, NULL, 0U)) return false;
    if (!nrf24_execute(NRF24_CMD_FLUSH_RX, NULL, NULL, 0U)) return false;

    /* 清标志后上电进发射（PTX），CE 低为 Standby-I */
    if (!nrf24_write_reg(NRF24_REG_STATUS, NRF24_STATUS_CLEAR_ALL)) return false;
    if (!nrf24_write_reg(NRF24_REG_CONFIG, NRF24_CONFIG_PTX)) return false;
    HAL_Delay(NRF24_STANDBY_DELAY_MS);

    s_nrf24_ready = true;
    return true;
}

bool nrf24_is_ready(void)
{
    return s_nrf24_ready;
}

bool nrf24_send(const uint8_t payload[NRF24_PAYLOAD_SIZE], Nrf24TxResult *result)
{
    uint8_t status = 0U;
    uint32_t start_ms;
    bool read_ok = true;

    if ((payload == NULL) || (result == NULL)) return false;
    memset(result, 0, sizeof(*result));
    if (!s_nrf24_ready) return false;

    HAL_GPIO_WritePin(NRF24_CE_PORT, NRF24_CE_PIN, GPIO_PIN_RESET);

    /* 清残留：上一帧 MAX_RT 可能留下未发完的 TX 负载，RX FIFO 也可能留有未读 ACK payload */
    if (!nrf24_execute(NRF24_CMD_FLUSH_TX, NULL, NULL, 0U)) return false;
    if (!nrf24_execute(NRF24_CMD_FLUSH_RX, NULL, NULL, 0U)) return false;
    if (!nrf24_write_reg(NRF24_REG_STATUS, NRF24_STATUS_CLEAR_ALL)) return false;

    /* 装填 32 字节静态负载 */
    if (!nrf24_execute(NRF24_CMD_W_TX_PAYLOAD, payload, NULL, NRF24_PAYLOAD_SIZE)) return false;

    /* CE 拉高触发单次发送；保持到 TX_DS 或 MAX_RT（或超时）后拉低 */
    HAL_GPIO_WritePin(NRF24_CE_PORT, NRF24_CE_PIN, GPIO_PIN_SET);
    nrf24_keep_ce_high();

    start_ms = HAL_GetTick();
    do
    {
        if (!nrf24_read_status(&status))
        {
            read_ok = false;
            break;
        }
        if ((status & NRF24_STATUS_FIFO_CLEAR) != 0U) break;
    } while ((uint32_t)(HAL_GetTick() - start_ms) < NRF24_TX_TIMEOUT_MS);

    HAL_GPIO_WritePin(NRF24_CE_PORT, NRF24_CE_PIN, GPIO_PIN_RESET);
    if (!read_ok) return false;

    if ((status & NRF24_STATUS_TX_DS) != 0U)
    {
        result->acked = true;
        /* 车端把遥测帧装入 ACK payload 时 RX_DR 与 TX_DS 同时置位：读出 32 字节 */
        if (((status & NRF24_STATUS_RX_DR) != 0U)
            && nrf24_execute(NRF24_CMD_R_RX_PAYLOAD, NULL, result->ack_payload, NRF24_PAYLOAD_SIZE))
        {
            result->has_ack_payload = true;
        }
    }

    /* 清 RX_DR/TX_DS/MAX_RT，并清掉 FIFO 残留（超时或 MAX_RT 的未发负载） */
    if (!nrf24_write_reg(NRF24_REG_STATUS, NRF24_STATUS_CLEAR_ALL)) return false;
    if (!nrf24_execute(NRF24_CMD_FLUSH_TX, NULL, NULL, 0U)) return false;
    if (!nrf24_execute(NRF24_CMD_FLUSH_RX, NULL, NULL, 0U)) return false;
    return true;
}
