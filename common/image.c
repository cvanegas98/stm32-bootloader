#include <string.h>
#include "image.h"
#include "crc32.h"
#include "flash.h"
#include "memmap.h"

int header_ok(const struct image_header *h, uint32_t slot)
{
    if (h->magic != IMAGE_MAGIC)
        return 0;
    if (h->header_crc != crc32(0, (const uint8_t *)h, sizeof(*h) - 4))
        return 0;
    if (h->load_addr != slot + IMAGE_OFFSET)
        return 0;
    return h->size > 0 && h->size <= IMAGE_MAX;
}

int image_ok(uint32_t slot)
{
    struct image_header h;

    flash_read_failed();    // clear any old error
    memcpy(&h, flash_ptr(slot), sizeof(h));
    if (flash_read_failed() || !header_ok(&h, slot))
        return 0;

    uint32_t crc = crc32(0, flash_ptr(slot + IMAGE_OFFSET), h.size);
    return !flash_read_failed() && crc == h.image_crc;
}
