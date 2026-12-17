#ifndef UART_H
#define UART_H

/**
  * @file    uart.h
  * @brief   USART1 调试串口（PA9/PA10，115200 8N1）：中断 + 环形缓冲非阻塞收发。
  *          发送方向给 VOFA JustFloat 波形，接收方向收 PC 端文本行命令（如 stop）
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 初始化：收发环形缓冲复位并启动 USART1 中断接收
   （USART1 外设由 CubeMX 的 MX_USART1_UART_Init 配置） */
void uart_init(void);

/* 非阻塞发送字节流：整段拷入 TX 环形缓冲后由中断发出；
   缓冲空闲不足 len 时返回 false 且不写入任何字节（避免半帧） */
bool uart_send_bytes(const uint8_t *data, uint16_t len);

/* 主循环取出已接收字节，返回实际长度 */
uint16_t uart_read_bytes(uint8_t *out, uint16_t max_len);

/* TX 环形缓冲当前空闲字节数（主循环调用），供上层判断整帧能否一次写入 */
uint16_t uart_tx_free(void);

/* 以下由 isr.c 的 HAL_UART 回调在中断上下文转调，模块外不直接调用 */
void uart_rx_complete_isr(void);
void uart_tx_complete_isr(void);
void uart_error_isr(void);

#endif /* UART_H */
