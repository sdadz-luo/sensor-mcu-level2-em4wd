#ifndef PROTO_H
#define PROTO_H

/**
  * @file    proto.h
  * @brief   车端 <-> 遥控器 32 字节无线协议帧编解码与 CRC-16/CCITT-FALSE
  *          多字节字段小端；CRC 覆盖字节 0–29（poly 0x1021、init 0xFFFF、无反转、xorout 0）
  *          字段格式见 docs/遥控器方案.md 第 9 节（与 remote-controller/code/proto.h 保持一致）
  * @author  sdadz-luo
  */

#include <stdbool.h>
#include <stdint.h>

#define PROTO_MAGIC          0x52U /* 固定 'R' */
#define PROTO_VERSION        0x02U /* 协议版本：v2 遥测速度字段为 float m/s、偏移调整 */
#define PROTO_TYPE_CONTROL   0x01U /* 上行控制帧 */
#define PROTO_TYPE_TELEMETRY 0x02U /* 下行遥测帧 */
#define PROTO_FRAME_SIZE     32U   /* 静态负载长度（字节） */
#define PROTO_CRC_OFFSET     30U   /* CRC 字段偏移 */
#define PROTO_CRC_DATA_SIZE  30U   /* CRC 覆盖长度（字节 0–29） */

/* 上行 flags 位 */
#define PROTO_FLAG_ARM   0x01U /* bit0 行驶使能 */
#define PROTO_FLAG_ESTOP 0x02U /* bit1 急停 */

/* 上行 mode_req（偏移 14，遥控器请求车端切换模式；0 无请求，重复发送幂等） */
#define PROTO_MODE_REQ_NONE   0U
#define PROTO_MODE_REQ_REMOTE 1U /* 请求进入遥控模式 */
#define PROTO_MODE_REQ_HOLD   2U /* 请求进入定距跟随模式 */
#define PROTO_MODE_REQ_EXIT   3U /* 请求退出演示回菜单 */

/* 下行 status 位 */
#define PROTO_STATUS_TOF_VALID     0x01U /* bit0 ToF 距离有效 */
#define PROTO_STATUS_STOPPED       0x02U /* bit1 车端输出被强制/处于 0 */
#define PROTO_STATUS_REMOTE_ACTIVE 0x04U /* bit2 车端处于遥控模式 */
#define PROTO_STATUS_TOF_READY     0x08U /* bit3 ToF 驱动初始化成功 */
#define PROTO_TOF_INVALID_MM       0xFFFFU /* TOF_VALID=0 时的距离字段值 */

/* 下行 mode（偏移 21，车端当前模式；数值与 AppMode 一致） */
#define PROTO_MODE_IDLE   0U /* 菜单/停车 */
#define PROTO_MODE_TRACK  1U /* 循迹 */
#define PROTO_MODE_REMOTE 2U /* 遥控 */
#define PROTO_MODE_HOLD   3U /* 定距跟随 */

/* 上行控制帧（遥控器 → 车端）字段 */
typedef struct
{
    uint8_t flags;             /* PROTO_FLAG_* 位组合 */
    uint16_t speed_limit_mm_s; /* 当前速度上限（0–1800 mm/s） */
    int16_t left_target_mm_s;  /* 左侧两轮目标速度（mm/s，正=前进） */
    int16_t right_target_mm_s; /* 右侧两轮目标速度（mm/s，正=前进） */
    uint8_t mode_req;          /* PROTO_MODE_REQ_* */
} ProtoControl;

/* 下行遥测帧（车端 → 遥控器，ACK payload）字段 */
typedef struct
{
    uint8_t status;             /* 偏移 4：PROTO_STATUS_* 位组合 */
    float left_speed_mps;       /* 偏移 6–9：左侧两轮实测平均速度（m/s，float LE） */
    float right_speed_mps;      /* 偏移 10–13：右侧两轮实测平均速度（m/s，float LE） */
    float speed_mps;            /* 偏移 14–17：车体平均速度（m/s，float LE） */
    uint16_t tof_distance_mm;   /* 偏移 18–19：最近有效目标距离（mm）；无效为 0xFFFF */
    uint8_t tof_target_count;   /* 偏移 20：本帧检测到的目标数（0–4） */
    uint8_t mode;               /* 偏移 21：PROTO_MODE_* */
} ProtoTelemetry;

/* CRC-16/CCITT-FALSE：data 为 NULL 时返回 0（不会误通过帧校验） */
uint16_t proto_crc16(const uint8_t *data, uint16_t length);

/* 校验并解析 32 字节上行控制帧（magic/version/type/CRC 任一不符返回 false 且不改写 control） */
bool proto_parse_control(const uint8_t frame[PROTO_FRAME_SIZE], ProtoControl *control);

/* 组装 32 字节下行遥测帧（含 zero 填充的 reserved 与末尾 CRC）；frame/telemetry 为 NULL 时忽略 */
void proto_encode_telemetry(uint8_t frame[PROTO_FRAME_SIZE], uint8_t seq, const ProtoTelemetry *telemetry);

#endif /* PROTO_H */
