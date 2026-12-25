/**
  * @file    proto.c
  * @brief   上下行 32 字节帧编解码与 CRC-16/CCITT-FALSE（字段格式见 docs/遥控器方案.md 第 9 节）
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

/* 小端 32 位浮点读（按字节拼装 IEEE-754 位型，避免非对齐强转） */
static float proto_read_float(const uint8_t *p)
{
    uint32_t bits = (uint32_t)p[0] |
                    ((uint32_t)p[1] << 8) |
                    ((uint32_t)p[2] << 16) |
                    ((uint32_t)p[3] << 24);
    float value;

    memcpy(&value, &bits, sizeof(value));
    return value;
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

void proto_encode_control(uint8_t frame[PROTO_FRAME_SIZE], uint8_t seq, const ProtoControl *control)
{
    uint16_t crc;

    if ((frame == NULL) || (control == NULL)) return;

    memset(frame, 0, PROTO_FRAME_SIZE);
    frame[0] = PROTO_MAGIC;
    frame[1] = PROTO_VERSION;
    frame[2] = PROTO_TYPE_CONTROL;
    frame[3] = seq;
    frame[4] = control->flags;
    /* frame[5] reserved = 0 */
    proto_write_le16(&frame[6], control->speed_limit_mm_s);
    proto_write_le16(&frame[8], (uint16_t)control->left_target_mm_s);
    proto_write_le16(&frame[10], (uint16_t)control->right_target_mm_s);
    /* frame[12..13] keys 预留、frame[14] mode_req、15..29 reserved 置 0 */
    frame[14] = control->mode_req;
    crc = proto_crc16(frame, PROTO_CRC_DATA_SIZE);
    proto_write_le16(&frame[PROTO_CRC_OFFSET], crc);
}

bool proto_parse_telemetry(const uint8_t frame[PROTO_FRAME_SIZE], ProtoTelemetry *telemetry)
{
    uint16_t crc;

    if ((frame == NULL) || (telemetry == NULL)) return false;
    if (frame[0] != PROTO_MAGIC) return false;
    if (frame[1] != PROTO_VERSION) return false;
    if (frame[2] != PROTO_TYPE_TELEMETRY) return false;

    crc = proto_crc16(frame, PROTO_CRC_DATA_SIZE);
    if (crc != proto_read_le16(&frame[PROTO_CRC_OFFSET])) return false;

    telemetry->status = frame[4];
    telemetry->left_speed_mps = proto_read_float(&frame[6]);
    telemetry->right_speed_mps = proto_read_float(&frame[10]);
    telemetry->speed_mps = proto_read_float(&frame[14]);
    telemetry->tof_distance_mm = proto_read_le16(&frame[18]);
    telemetry->tof_target_count = frame[20];
    telemetry->mode = frame[21];
    return true;
}
