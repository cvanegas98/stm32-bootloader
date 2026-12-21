#ifndef IMAGE_H
#define IMAGE_H

#include <stdint.h>

#define IMAGE_MAGIC 0x544F4F42u   // "BOOT"

// Sits at the start of a slot. tools/pack_image.py makes the same layout.
struct image_header {
    uint32_t magic;
    uint32_t version;
    uint32_t load_addr;     // where the image was linked to run
    uint32_t size;          // image bytes, header not included
    uint32_t image_crc;
    uint32_t reserved[2];
    uint32_t header_crc;    // CRC of everything above
};

// Is the header itself undamaged and does it belong in this slot?
int header_ok(const struct image_header *h, uint32_t slot);

// Checks the header and then the whole image in flash.
int image_ok(uint32_t slot);

#endif
