/**
  * @file    proto.c
  * @brief   车端上下行 32 字节帧编解码与 CRC-16/CCITT-FALSE（字段格式见 docs/遥控器方案.md 第 9 节）
  * @author  sdadz-luo
  */

#include "headline.h"

#define PROTO_CRC_POLY 0x1021U /* CRC-16/CCITT-FALSE 多项式 */

/* 小端 16 位读（按字节拼装，避免非对齐强转） */
static uint16_t proto_read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8));
}

/* 小端 16 位写 */
static void proto_write_le16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value & 0xFFU);
    p[1] = (uint8_t)((value >> 8) & 0xFFU);
}

/* 小端 32 位浮点写（IEEE-754 位型按字节拆装，避免非对齐强转） */
static void proto_write_float(uint8_t *p, float value)
{
    uint32_t bits;

    memcpy(&bits, &value, sizeof(bits));
    p[0] = (uint8_t)(bits & 0xFFU);
    p[1] = (uint8_t)((bits >> 8) & 0xFFU);
    p[2] = (uint8_t)((bits >> 16) & 0xFFU);
    p[3] = (uint8_t)((bits >> 24) & 0xFFU);
}

uint16_t proto_crc16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFFU;
    uint16_t i;
    uint8_t bit;

    if (data == NULL) return 0U;

    for (i = 0U; i < length; i++)
    {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 0x8000U) != 0U)
            {
                crc = (uint16_t)((crc << 1) ^ PROTO_CRC_POLY);
            }
            else
            {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

bool proto_parse_control(const uint8_t frame[PROTO_FRAME_SIZE], ProtoControl *control)
{
    uint16_t crc;

    if ((frame == NULL) || (control == NULL)) return false;
    if (frame[0] != PROTO_MAGIC) return false;
    if (frame[1] != PROTO_VERSION) return false;
    if (frame[2] != PROTO_TYPE_CONTROL) return false;

    crc = proto_crc16(frame, PROTO_CRC_DATA_SIZE);
    if (crc != proto_read_le16(&frame[PROTO_CRC_OFFSET])) return false;

    control->flags = frame[4];
    control->speed_limit_mm_s = proto_read_le16(&frame[6]);
    control->left_target_mm_s = (int16_t)proto_read_le16(&frame[8]);
    control->right_target_mm_s = (int16_t)proto_read_le16(&frame[10]);
    control->mode_req = frame[14];
    return true;
}

void proto_encode_telemetry(uint8_t frame[PROTO_FRAME_SIZE], uint8_t seq, const ProtoTelemetry *telemetry)
{
    uint16_t crc;

    if ((frame == NULL) || (telemetry == NULL)) return;

    memset(frame, 0, PROTO_FRAME_SIZE);
    frame[0] = PROTO_MAGIC;
    frame[1] = PROTO_VERSION;
    frame[2] = PROTO_TYPE_TELEMETRY;
    frame[3] = seq;
    frame[4] = telemetry->status;
    /* frame[5] reserved = 0 */
    proto_write_float(&frame[6], telemetry->left_speed_mps);
    proto_write_float(&frame[10], telemetry->right_speed_mps);
    proto_write_float(&frame[14], telemetry->speed_mps);
    proto_write_le16(&frame[18], telemetry->tof_distance_mm);
    frame[20] = telemetry->tof_target_count;
    frame[21] = telemetry->mode;
    /* frame[22..29] reserved 保留置 0 */
    crc = proto_crc16(frame, PROTO_CRC_DATA_SIZE);
    proto_write_le16(&frame[PROTO_CRC_OFFSET], crc);
}
