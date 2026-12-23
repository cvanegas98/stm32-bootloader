#include <stddef.h>
#include <string.h>
#include "image.h"
#include "crc32.h"
#include "flash.h"
#include "memmap.h"
#include "monocypher-ed25519.h"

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

// The hash is part of what gets signed, so this covers the image too.
int signature_ok(const struct image_header *h)
{
    return crypto_ed25519_check(h->signature, public_key, (const uint8_t *)h,
                                offsetof(struct image_header, signature)) == 0;
}

int hash_ok(const struct image_header *h, uint32_t slot)
{
    uint8_t hash[64];

    flash_read_failed();    // clear any old error
    crypto_sha512(hash, flash_ptr(slot + IMAGE_OFFSET), h->size);
    return !flash_read_failed() && memcmp(hash, h->hash, sizeof(hash)) == 0;
}

int image_ok(uint32_t slot)
{
    struct image_header h;

    flash_read_failed();    // clear any old error
    memcpy(&h, flash_ptr(slot), sizeof(h));
    return !flash_read_failed() && header_ok(&h, slot) && signature_ok(&h) && hash_ok(&h, slot);
}
