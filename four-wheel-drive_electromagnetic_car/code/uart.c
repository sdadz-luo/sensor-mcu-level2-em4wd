/**
  * @file    uart.c
  * @brief   USART1 调试串口驱动：中断 + 环形缓冲非阻塞只发送（VOFA 调试波形）
  * @author  sdadz-luo
  */

#include "headline.h"

/* 环形缓冲大小为 2 的幂，掩码回绕：TX 512 B（约 14 帧 JustFloat） */
#define UART_TX_BUF_SIZE 512U /* 发送缓冲（字节） */
#define UART_TX_BUF_MASK (UART_TX_BUF_SIZE - 1U)

/* 发送环：head 主循环推进，tail 发送完成中断推进；chunk 为在途连续段长度 */
static uint8_t s_tx_buf[UART_TX_BUF_SIZE];
static volatile uint16_t s_tx_head;
static volatile uint16_t s_tx_tail;
static volatile uint16_t s_tx_chunk;
static volatile bool s_tx_busy; /* HAL 发送在途 */

/* 启动一段连续发送（调用方已关中断或处于 USART1 中断上下文） */
static void uart_tx_start_locked(void)
{
    uint16_t avail;
    uint16_t chunk_len;

    if (s_tx_busy) return;

    avail = (uint16_t)((s_tx_head - s_tx_tail) & UART_TX_BUF_MASK);
    if (avail == 0U) return;

    chunk_len = (uint16_t)(UART_TX_BUF_SIZE - s_tx_tail); /* 一次只发连续段 */
    if (chunk_len > avail) chunk_len = avail;

    if (HAL_UART_Transmit_IT(&huart1, &s_tx_buf[s_tx_tail], chunk_len) == HAL_OK)
    {
        s_tx_chunk = chunk_len;
        s_tx_busy = true;
    }
}

void uart_init(void)
{
    s_tx_head = 0U;
    s_tx_tail = 0U;
    s_tx_chunk = 0U;
    s_tx_busy = false;
}

bool uart_send_bytes(const uint8_t *data, uint16_t len)
{
    uint16_t head;
    uint16_t tail;
    uint16_t used;
    uint16_t free_bytes;
    uint16_t first;
    uint16_t new_head;
    uint32_t primask;

    if (len == 0U) return true;

    /* ISR 只推进 tail，快照保守安全 */
    head = s_tx_head;
    tail = s_tx_tail;
    used = (uint16_t)((head - tail) & UART_TX_BUF_MASK);
    free_bytes = (uint16_t)(UART_TX_BUF_SIZE - 1U - used);
    if (len > free_bytes) return false; /* 放不下整段：不写半帧 */

    /* 先写空闲区，再关中断推进 head 并启动发送 */
    first = (uint16_t)(UART_TX_BUF_SIZE - head);
    if (first > len) first = len;
    memcpy(&s_tx_buf[head], data, first);
    if (len > first) memcpy(&s_tx_buf[0], data + first, (size_t)(len - first));

    new_head = (uint16_t)((head + len) & UART_TX_BUF_MASK);

    primask = __get_PRIMASK();
    __disable_irq();
    s_tx_head = new_head;
    uart_tx_start_locked();
    __set_PRIMASK(primask);
    return true;
}

uint16_t uart_tx_free(void)
{
    uint16_t head = s_tx_head;
    uint16_t tail = s_tx_tail;
    uint16_t used = (uint16_t)((head - tail) & UART_TX_BUF_MASK);

    return (uint16_t)(UART_TX_BUF_SIZE - 1U - used);
}

void uart_tx_complete_isr(void)
{
    s_tx_tail = (uint16_t)((s_tx_tail + s_tx_chunk) & UART_TX_BUF_MASK);
    s_tx_chunk = 0U;
    s_tx_busy = false;
    uart_tx_start_locked(); /* 有待发数据则续发下一段 */
}
