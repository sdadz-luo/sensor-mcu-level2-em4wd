#ifndef VOFA_H
#define VOFA_H

/**
  * @file    vofa.h
  * @brief   VOFA+ JustFloat 协议：通道数据组帧与波形发送（USART1，115200 8N1）
  * @author  sdadz-luo
  */

#include <stdint.h>

/* JustFloat 协议常量：每通道 1 个 float 占 4 字节，帧尾固定 4 字节 */
#define VOFA_FLOAT_BYTES 4U
#define VOFA_TAIL_BYTES  4U

/* 单帧通道数上限（发送端在栈上组整帧，上限约束栈缓冲大小） */
#define VOFA_MAX_CHANNELS 16U

/* JustFloat 帧长 = 通道数×VOFA_FLOAT_BYTES + VOFA_TAIL_BYTES，供调用方预留缓冲 */
#define VOFA_FRAME_LEN(ch_count) ((uint16_t)(ch_count) * VOFA_FLOAT_BYTES + VOFA_TAIL_BYTES)

/* 组帧：count 路 float 小端写入 out（容量须 ≥ VOFA_FRAME_LEN(count)），
   帧尾 0x00 0x00 0x80 0x7F，返回帧长；只做字节转换，不碰 IO。
   channels/out 为 NULL 或 count 为 0 时返回 0 */
uint16_t vofa_pack_frame(const float *channels, uint8_t count, uint8_t *out);

/* 组帧并经 USART1 发送：发送缓冲放不下整帧时整帧丢弃（不阻塞、不发半帧） */
void vofa_send(const float *channels, uint8_t count);

#endif /* VOFA_H */
