#ifndef NRF24_H
#define NRF24_H

/**
  * @file    nrf24.h
  * @brief   NRF24L01+ 遥控发射驱动（PTX；SPI2：PB13 SCK / PB14 MISO / PB15 MOSI，9 MHz；
  *          CE=PB11、CSN=PB12）；每次发送 32 字节静态负载并读取 ACK payload 遥测
  *          无线参数与车端 four-wheel-drive_electromagnetic_car/code/nrf24.h 一致
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 无线参数：必须与车端接收驱动完全一致 */
#define NRF24_RF_CHANNEL    76U  /* 载波 2476 MHz（0–125 对应 2400–2525 MHz） */
#define NRF24_PAYLOAD_SIZE  32U  /* 静态负载宽度（字节，1–32） */
#define NRF24_ADDRESS_WIDTH 5U   /* 地址宽度（字节，3–5） */
#define NRF24_TX_ADDRESS    {0x43U, 0x41U, 0x52U, 0x30U, 0x31U} /* 5 字节地址 "CAR01" */

/* 单帧发送结果（未就绪/SPI 失败时 nrf24_send 返回 false，result 不保证有效） */
typedef struct
{
    bool acked;                       /* 收到硬件 ACK（TX_DS 置位） */
    bool has_ack_payload;             /* ACK 携带 32 字节负载并已读入 ack_payload */
    uint8_t ack_payload[NRF24_PAYLOAD_SIZE]; /* 车端遥测帧（原始字节，由 proto 解析） */
} Nrf24TxResult;

/* 初始化：CE 低/CSN 高，回读 RF_CH 确认模块在线，配置 PTX（自动应答 Pipe0 +
   自动重发 ARC=3/ARD=250 µs + 地址/负载宽度）；失败返回 false（不阻塞，主循环可重试） */
bool nrf24_init(void);

/* 模块是否已初始化成功 */
bool nrf24_is_ready(void);

/* 发送一帧 32 字节静态负载（阻塞等待 TX_DS/MAX_RT，超时 5 ms）；
   返回 false 表示未就绪/SPI 失败/参数空指针；返回 true 时 result 给出 ACK 与载荷状态。
   仅主循环调用，不得在中断内调用（内部 HAL SPI 阻塞接口依赖 SysTick） */
bool nrf24_send(const uint8_t payload[NRF24_PAYLOAD_SIZE], Nrf24TxResult *result);

#endif /* NRF24_H */
