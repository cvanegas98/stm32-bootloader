#ifndef PACKET_H
#define PACKET_H

#include <stdint.h>

// 0xA5 | type (1) | length (2) | data (0 to 260) | CRC-32 (4)
// The CRC covers type, length and data. Numbers are little-endian.
#define PACKET_START     0xA5
#define PACKET_MAX_DATA  260
#define PACKET_MAX_SIZE  (PACKET_MAX_DATA + 8)

struct packet {
    uint8_t  type;
    uint16_t len;
    uint8_t  data[PACKET_MAX_DATA];
};

struct packet_reader {
    uint8_t  buf[PACKET_MAX_SIZE];
    uint32_t count;
};

// Give it one received byte at a time.
// Returns 1 when a good packet is in *out, -1 if it was damaged, else 0.
int packet_read(struct packet_reader *r, uint8_t byte, struct packet *out);

// Writes a whole packet to out and returns how many bytes it is.
uint32_t packet_build(uint8_t *out, uint8_t type, const void *data, uint16_t len);

#endif
