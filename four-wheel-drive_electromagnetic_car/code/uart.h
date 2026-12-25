#ifndef UART_H
#define UART_H

/**
  * @file    uart.h
  * @brief   USART1 调试串口（115200 8N1）：中断 + 环形缓冲非阻塞只发送（VOFA 调试波形）
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

/* 初始化发送缓冲（USART1 外设由 CubeMX 配置；串口只作调试输出，不接收命令） */
void uart_init(void);

/* 非阻塞整段入 TX 环（空间不足返回 false 且不写入）；成功由中断发送 */
bool uart_send_bytes(const uint8_t *data, uint16_t len);

/* TX 环当前空闲字节数 */
uint16_t uart_tx_free(void);

/* 以下由 isr.c 的 HAL_UART_TxCpltCallback 在中断上下文转调 */
void uart_tx_complete_isr(void);

#endif /* UART_H */
