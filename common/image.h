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
    uint8_t  hash[64];      // SHA-512 of the image
    uint8_t  signature[64]; // Ed25519, signs everything above
    uint32_t header_crc;    // CRC of everything above
};

// Made by tools/make_key.py. Only the matching private key can sign an image.
extern const uint8_t public_key[32];

// Is the header itself undamaged and does it belong in this slot?
int header_ok(const struct image_header *h, uint32_t slot);

// Was the header signed with our private key?
int signature_ok(const struct image_header *h);

// Is the image in flash the one that the header describes?
int hash_ok(const struct image_header *h, uint32_t slot);

// All of the above, for whatever is in this slot now.
int image_ok(uint32_t slot);

#endif
