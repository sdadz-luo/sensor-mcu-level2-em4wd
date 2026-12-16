/**
  * @file    uart.c
  * @brief   USART1 调试串口驱动（框架占位）
  * @author  sdadz-luo
  */

#include "headline.h"

void uart_init(void)
{
}

bool uart_send_bytes(const uint8_t *data, uint16_t len)
{
    (void)data;
    (void)len;
    return false;
}

uint16_t uart_read_bytes(uint8_t *out, uint16_t max_len)
{
    (void)out;
    (void)max_len;
    return 0U;
}
