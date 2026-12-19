#ifndef UART_H
#define UART_H

/**
  * @file    uart.h
  * @brief   USART1 调试串口（115200 8N1）：中断 + 环形缓冲非阻塞收发
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 初始化缓冲并启动 USART1 中断接收 */
void uart_init(void);

/* 非阻塞整段入 TX 环（空间不足返回 false 且不写入）；成功由中断发送 */
bool uart_send_bytes(const uint8_t *data, uint16_t len);

/* 主循环从 RX 环取已收字节，返回实际长度 */
uint16_t uart_read_bytes(uint8_t *out, uint16_t max_len);

/* 清空 RX 环（丢弃已收未读字节；状态切换时丢弃积压命令） */
void uart_rx_flush(void);

/* TX 环当前空闲字节数 */
uint16_t uart_tx_free(void);

/* 以下由 isr.c 的 HAL_UART 回调在中断上下文转调 */
void uart_rx_complete_isr(void);
void uart_tx_complete_isr(void);
void uart_error_isr(void);

#endif /* UART_H */
