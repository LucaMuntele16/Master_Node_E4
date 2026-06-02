#include "protocol.h"
#include <string.h>

uint8_t proto_crc8(const uint8_t *data, uint16_t len)
{
    uint8_t crc = 0x00U;

    if ((data == NULL) && (len > 0U))
    {
        return 0U;
    }

    for (uint16_t i = 0; i < len; i++)
    {
        crc ^= data[i];

        for (uint8_t bit = 0; bit < 8U; bit++)
        {
            if ((crc & 0x80U) != 0U)
            {
                crc = (uint8_t)((crc << 1U) ^ 0x07U);
            }
            else
            {
                crc <<= 1U;
            }
        }
    }

    return crc;
}

uint16_t proto_build_frame(uint8_t sender,
                           uint8_t target,
                           uint8_t type,
                           const uint8_t *payload,
                           uint8_t payload_len,
                           uint8_t *out_buf)
{
    uint16_t idx = 0U;
    uint8_t crc;

    if (out_buf == NULL)
    {
        return 0U;
    }

    if (payload_len > MAX_PAYLOAD_LEN)
    {
        return 0U;
    }

    if ((payload_len > 0U) && (payload == NULL))
    {
        return 0U;
    }

    out_buf[idx++] = FRAME_START;
    out_buf[idx++] = sender;
    out_buf[idx++] = target;
    out_buf[idx++] = type;
    out_buf[idx++] = payload_len;

    for (uint8_t i = 0U; i < payload_len; i++)
    {
        out_buf[idx++] = payload[i];
    }

    crc = proto_crc8(&out_buf[1], (uint16_t)(4U + payload_len));
    out_buf[idx++] = crc;
    out_buf[idx++] = FRAME_STOP;

    return idx;
}

bool proto_parse_frame(const uint8_t *buf, uint16_t len, proto_msg_t *msg)
{
    uint8_t payload_len;
    uint8_t crc_calc;
    uint8_t crc_recv;

    if ((buf == NULL) || (msg == NULL))
    {
        return false;
    }

    if (len < 7U)
    {
        return false;
    }

    if ((buf[0] != FRAME_START) || (buf[len - 1U] != FRAME_STOP))
    {
        return false;
    }

    payload_len = buf[4];

    if (payload_len > MAX_PAYLOAD_LEN)
    {
        return false;
    }

    if (len != (uint16_t)(payload_len + 7U))
    {
        return false;
    }

    crc_calc = proto_crc8(&buf[1], (uint16_t)(4U + payload_len));
    crc_recv = buf[5U + payload_len];

    if (crc_calc != crc_recv)
    {
        return false;
    }

    msg->sender = buf[1];
    msg->target = buf[2];
    msg->type   = buf[3];
    msg->length = payload_len;

    memset(msg->data, 0, sizeof(msg->data));
    memcpy(msg->data, &buf[5], payload_len);

    return true;
}