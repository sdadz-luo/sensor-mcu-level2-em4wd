#ifndef UART_H
#define UART_H

/**
  * @file    uart.h
  * @brief   USART1 调试串口（PA9/PA10，115200）：printf 重定向、发送与接收缓冲
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 初始化：发送/接收缓冲复位（UART 外设由 MX_USART1_UART_Init 配置） */
void uart_init(void);

/* 非阻塞发送字节流；缓冲满返回 false */
bool uart_send_bytes(const uint8_t *data, uint16_t len);

/* 取出已接收字节（调试命令/协议解析用），返回实际长度 */
uint16_t uart_read_bytes(uint8_t *out, uint16_t max_len);

#endif /* UART_H */
