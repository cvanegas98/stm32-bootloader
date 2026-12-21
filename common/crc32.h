#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>

// Same CRC-32 as Python's zlib.crc32. Start with crc = 0. To do the data in
// pieces, pass the last result back in.
uint32_t crc32(uint32_t crc, const uint8_t *data, uint32_t len);

#endif
