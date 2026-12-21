#include <string.h>
#include "packet.h"
#include "crc32.h"

int packet_read(struct packet_reader *r, uint8_t byte, struct packet *out)
{
    if (r->count == 0 && byte != PACKET_START)
        return 0;                       // not in a packet, skip junk

    r->buf[r->count++] = byte;
    if (r->count < 4)
        return 0;

    uint16_t len = r->buf[2] | (r->buf[3] << 8);
    if (len > PACKET_MAX_DATA) {
        r->count = 0;
        return -1;
    }
    if (r->count < len + 8u)
        return 0;

    r->count = 0;                       // ready for the next packet
    uint32_t crc;
    memcpy(&crc, &r->buf[4 + len], 4);
    if (crc != crc32(0, &r->buf[1], len + 3u))
        return -1;

    out->type = r->buf[1];
    out->len = len;
    memcpy(out->data, &r->buf[4], len);
    return 1;
}

uint32_t packet_build(uint8_t *out, uint8_t type, const void *data, uint16_t len)
{
    out[0] = PACKET_START;
    out[1] = type;
    out[2] = len & 0xFF;
    out[3] = len >> 8;
    if (len > 0)
        memcpy(&out[4], data, len);
    uint32_t crc = crc32(0, &out[1], len + 3u);
    memcpy(&out[4 + len], &crc, 4);
    return len + 8u;
}
