

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

#define FW_VERSION_MAJOR            1U
#define FW_VERSION_MINOR            1U

#define NODE_ID                     0x01U
#define MASTER_ID                   0x04U
#define BROADCAST_ID                0xFFU

#define FRAME_START                 0xAAU
#define FRAME_STOP                  0x55U

#define MSG_DATA_REQ                0x10U
#define MSG_DATA_RESP               0x20U
#define MSG_ACTUATOR_CMD            0x30U
#define MSG_ACK                     0x40U
#define MSG_HEARTBEAT               0x50U
#define MSG_ERROR                   0xFFU

#define TICK_MS                     10U
#define SENSOR_PERIOD_MS            1000U
#define HEARTBEAT_PERIOD_MS         2000U
#define LED_PERIOD_MS               500U
#define RX_FRAME_TIMEOUT_MS         100U

#define MAX_PAYLOAD_LEN             32U
#define MAX_FRAME_LEN               (1U + 1U + 1U + 1U + 1U + MAX_PAYLOAD_LEN + 1U + 1U)

#define SENSOR_FLAG_TEMP_VALID      (1U << 0)
#define SENSOR_FLAG_HUM_VALID       (1U << 1)
#define SENSOR_FLAG_LIGHT_VALID     (1U << 2)
#define SENSOR_FLAG_AIR_VALID       (1U << 3)
#define SENSOR_FLAG_PRESENCE_VALID  (1U << 4)

#define ERR_NONE                    0x00U
#define ERR_SENSOR_FAIL             0x01U
#define ERR_FRAME_FAIL              0x02U
#define ERR_UNKNOWN_CMD             0x03U
#define ERR_TIMEOUT                 0x04U

typedef struct
{
    uint8_t sender;
    uint8_t target;
    uint8_t type;
    uint8_t length;
    uint8_t data[MAX_PAYLOAD_LEN];
} proto_msg_t;

uint8_t proto_crc8(const uint8_t *data, uint16_t len);

uint16_t proto_build_frame(uint8_t sender,
                           uint8_t target,
                           uint8_t type,
                           const uint8_t *payload,
                           uint8_t payload_len,
                           uint8_t *out_buf);

bool proto_parse_frame(const uint8_t *buf, uint16_t len, proto_msg_t *msg);

#endif