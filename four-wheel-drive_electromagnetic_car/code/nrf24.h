#ifndef NRF24_H
#define NRF24_H

/**
  * @file    nrf24.h
  * @brief   NRF24L01+ 遥控接收驱动（SPI3：PC10 SCK / PC11 MISO / PC12 MOSI，7.5 MHz；
  *          CSN=PA15、CE=PB0；IRQ=PC0 未使用，接收判定读 STATUS.RX_DR 轮询）
  *          PRX + ACK payload：每收到一帧上行控制帧后装载下一帧遥测（W_ACK_PAYLOAD）
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 无线参数：遥控器发射端必须与以下 4 项完全一致 */
#define NRF24_RF_CHANNEL    76U  /* 载波 2476 MHz（0–125 对应 2400–2525 MHz） */
#define NRF24_PAYLOAD_SIZE  32U  /* 静态负载宽度（字节，1–32） */
#define NRF24_ADDRESS_WIDTH 5U   /* 地址宽度（字节，3–5） */
#define NRF24_RX_ADDRESS    {0x43U, 0x41U, 0x52U, 0x30U, 0x31U} /* 5 字节地址 "CAR01" */

/* 初始化：CSN 高/CE 低，回读 RF_CH 确认模块在线，配置 Pipe0 接收：
   5 字节地址、32 字节静态负载、1 Mbps、0 dBm、2 字节 CRC、自动应答 + ACK payload（FEATURE.EN_ACK_PAY=1）；
   模块未接或 SPI 异常返回 false（不阻塞启动，主循环调用） */
bool nrf24_init(void);

/* 接收 FIFO 是否有新数据（读 STATUS.RX_DR）；未初始化或 SPI 失败返回 false */
bool nrf24_data_ready(void);

/* 读取一帧静态负载（正好 NRF24_PAYLOAD_SIZE 字节）并清 RX_DR；
   无数据/未初始化/SPI 失败返回 false 且不改写 payload */
bool nrf24_read_payload(uint8_t payload[NRF24_PAYLOAD_SIZE]);

/* 丢弃 RX FIFO 残留并清 RX_DR，用于协议超时或重新同步 */
void nrf24_flush_rx(void);

/* 装载一帧 32 字节 ACK payload（先 FLUSH_TX 清旧载荷，再 W_ACK_PAYLOAD Pipe0）：
   收到的下一帧有效上行数据的自动应答会把它带回给遥控器；返回 false 表示未就绪/SPI 失败。
   仅主循环调用（依赖 SysTick） */
bool nrf24_load_ack_payload(const uint8_t payload[NRF24_PAYLOAD_SIZE]);

/* 模块是否已初始化成功 */
bool nrf24_is_ready(void);

#endif /* NRF24_H */
