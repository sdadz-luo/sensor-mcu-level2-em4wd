/**
  * @file    uart.c
  * @brief   USART1 调试串口驱动：中断 + 环形缓冲非阻塞收发
  * @author  sdadz-luo
  */

#include "headline.h"

/* 环形缓冲长度为 2 的幂，索引用掩码回绕。
   TX 512 B 可暂存 14 帧以上 8 通道 JustFloat（36 B/帧）；RX 128 B 足够容纳 PC 命令行 */
#define UART_TX_BUF_SIZE 512U  /* 发送环形缓冲大小（字节） */
#define UART_TX_BUF_MASK (UART_TX_BUF_SIZE - 1U) /* 发送缓冲下标回绕掩码 */
#define UART_RX_BUF_SIZE 128U  /* 接收环形缓冲大小（字节） */
#define UART_RX_BUF_MASK (UART_RX_BUF_SIZE - 1U) /* 接收缓冲下标回绕掩码 */

/* 发送环形缓冲：head 由主循环写，tail 由 USART1 发送完成中断推进；
   s_tx_chunk 记录在途连续段长度，完成回调据此推进 tail；
   s_tx_busy 表示 HAL_UART_Transmit_IT 正在发送，置位期间不重复启动 */
static uint8_t s_tx_buf[UART_TX_BUF_SIZE]; /* 发送数据环形缓冲 */
static volatile uint16_t s_tx_head;        /* 发送写指针：主循环推进 */
static volatile uint16_t s_tx_tail;        /* 发送读指针：发送完成中断推进 */
static volatile uint16_t s_tx_chunk;       /* 在途发送连续段长度（字节） */
static volatile bool s_tx_busy;            /* HAL 发送在途标志 */

/* 接收环形缓冲：head 由接收中断写，tail 由主循环读 */
static uint8_t s_rx_buf[UART_RX_BUF_SIZE]; /* 接收数据环形缓冲 */
static volatile uint16_t s_rx_head;        /* 接收写指针：接收中断推进 */
static volatile uint16_t s_rx_tail;        /* 接收读指针：主循环推进 */

static uint8_t s_rx_byte; /* HAL_UART_Receive_IT 的单字节落点 */

/* 启动一段连续发送：调用者须已关中断，或处于 USART1 中断上下文 */
static void uart_tx_start_locked(void)
{
    uint16_t avail;
    uint16_t chunk_len;

    if (s_tx_busy) return;

    avail = (uint16_t)((s_tx_head - s_tx_tail) & UART_TX_BUF_MASK);
    if (avail == 0U) return;

    /* HAL_UART_Transmit_IT 一次只接受连续缓冲：发到环尾或数据末尾为止 */
    chunk_len = (uint16_t)(UART_TX_BUF_SIZE - s_tx_tail);
    if (chunk_len > avail) chunk_len = avail;

    if (HAL_UART_Transmit_IT(&huart1, &s_tx_buf[s_tx_tail], chunk_len) == HAL_OK)
    {
        s_tx_chunk = chunk_len;
        s_tx_busy = true;
    }
}

/* 启动单字节中断接收（初始化、接收完成与错误恢复后调用） */
static void uart_rx_arm(void)
{
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1U);
}

void uart_init(void)
{
    s_tx_head = 0U;
    s_tx_tail = 0U;
    s_tx_chunk = 0U;
    s_tx_busy = false;
    s_rx_head = 0U;
    s_rx_tail = 0U;
    uart_rx_arm();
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

    /* 读取 head/tail 快照；ISR 只推进 tail（释放空间），快照偏保守安全 */
    head = s_tx_head;
    tail = s_tx_tail;
    used = (uint16_t)((head - tail) & UART_TX_BUF_MASK);
    free_bytes = (uint16_t)(UART_TX_BUF_SIZE - 1U - used);
    if (len > free_bytes) return false; /* 放不下整段：不写入，不留半帧 */

    /* 数据先拷入 [head, head+len) 空闲区：ISR 只读 tail 到旧 head 之间，
       不会碰这段区域；拷完再在临界区推进 head 并启动发送 */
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

uint16_t uart_read_bytes(uint8_t *out, uint16_t max_len)
{
    uint16_t count = 0U;

    while ((count < max_len) && (s_rx_tail != s_rx_head))
    {
        out[count] = s_rx_buf[s_rx_tail];
        count++;
        s_rx_tail = (uint16_t)((s_rx_tail + 1U) & UART_RX_BUF_MASK);
    }
    return count;
}

uint16_t uart_tx_free(void)
{
    uint16_t head = s_tx_head;
    uint16_t tail = s_tx_tail;
    uint16_t used = (uint16_t)((head - tail) & UART_TX_BUF_MASK);

    return (uint16_t)(UART_TX_BUF_SIZE - 1U - used);
}

void uart_rx_complete_isr(void)
{
    uint16_t next = (uint16_t)((s_rx_head + 1U) & UART_RX_BUF_MASK);

    if (next != s_rx_tail) /* 缓冲满则丢弃新字节，不覆盖未读数据 */
    {
        s_rx_buf[s_rx_head] = s_rx_byte;
        s_rx_head = next;
    }
    uart_rx_arm();
}

void uart_tx_complete_isr(void)
{
    s_tx_tail = (uint16_t)((s_tx_tail + s_tx_chunk) & UART_TX_BUF_MASK);
    s_tx_chunk = 0U;
    s_tx_busy = false;
    uart_tx_start_locked(); /* 还有待发数据则续发下一连续段 */
}

void uart_error_isr(void)
{
    /* ORE 等阻塞错误使 HAL 中止接收并复位 RxState，需要重新武装；
       FE/NE/PE 等非阻塞错误接收仍在进行（RxState 非 READY），不重复启动 */
    if (huart1.RxState == HAL_UART_STATE_READY) uart_rx_arm();
}
