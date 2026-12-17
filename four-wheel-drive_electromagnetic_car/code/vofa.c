/**
  * @file    vofa.c
  * @brief   VOFA+ JustFloat 协议组帧与发送
  * @author  sdadz-luo
  */

#include "headline.h"

/* 帧尾：小端 0x7F800000（+Inf），正常采样值不会出现该字节序列 */
static const uint8_t s_vofa_tail[VOFA_TAIL_BYTES] = {0x00U, 0x00U, 0x80U, 0x7FU};

uint16_t vofa_pack_frame(const float *channels, uint8_t count, uint8_t *out)
{
    uint16_t data_len;
    uint16_t frame_len;

    if ((channels == NULL) || (out == NULL) || (count == 0U)) return 0U;

    /* Cortex-M 为小端，float 数组的内存镜像即 JustFloat 线格式 */
    data_len = (uint16_t)((uint16_t)count * VOFA_FLOAT_BYTES);
    frame_len = (uint16_t)(data_len + VOFA_TAIL_BYTES);
    memcpy(out, channels, data_len);
    memcpy(&out[data_len], s_vofa_tail, VOFA_TAIL_BYTES);
    return frame_len;
}

void vofa_send(const float *channels, uint8_t count)
{
    uint8_t frame[VOFA_FRAME_LEN(VOFA_MAX_CHANNELS)];
    uint16_t frame_len;

    if ((channels == NULL) || (count == 0U) || (count > VOFA_MAX_CHANNELS)) return;

    frame_len = vofa_pack_frame(channels, count, frame);
    if (frame_len == 0U) return;
    if (uart_tx_free() < frame_len) return; /* 整帧放不下：丢弃以保持波形流无半帧 */
    (void)uart_send_bytes(frame, frame_len);
}
