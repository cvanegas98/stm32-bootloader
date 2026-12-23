#include <string.h>
#include "update.h"
#include "boot.h"
#include "flash.h"
#include "memmap.h"

void update_init(struct update *u, uint32_t slot)
{
    memset(u, 0, sizeof(*u));
    u->slot = slot;
}

// Writes any number of bytes, 8 at a time. Fills the last 8 with 0xFF.
static int write_and_check(uint32_t addr, const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0; i < len; i += 8) {
        uint8_t chunk[8];
        uint32_t n = len - i < 8 ? len - i : 8;

        memset(chunk, 0xFF, 8);
        memcpy(chunk, &data[i], n);
        if (flash_write8(addr + i, chunk) != 0)
            return -1;
        if (memcmp(flash_ptr(addr + i), chunk, 8) != 0)
            return -1;
    }
    return 0;
}

// Each handler returns 0 for ACK, or the reason for a NAK.

static int do_begin(struct update *u)
{
    struct image_header h;

    if (u->pkt.len != sizeof(h))
        return ERR_HEADER;
    memcpy(&h, u->pkt.data, sizeof(h));
    if (!header_ok(&h, u->slot))
        return ERR_HEADER;
    if (!signature_ok(&h))              // refused before anything is erased
        return ERR_SIGNATURE;
    if (h.version < boot_min_version())
        return ERR_OLD;

    u->active = 0;
    u->done = 0;
    if (boot_cancel_trial() != 0)       // stop trusting this slot first
        return ERR_FLASH;
    // The header page goes first, so the old image stops being valid
    // before any of it is erased.
    uint32_t end = u->slot + IMAGE_OFFSET + h.size;
    for (uint32_t page = u->slot; page < end; page += PAGE_SIZE) {
        if (flash_erase_page(page) != 0)
            return ERR_FLASH;
    }
    u->header = h;
    u->next = 0;
    u->active = 1;
    return 0;
}

static int do_data(struct update *u)
{
    uint32_t offset;

    if (!u->active || u->pkt.len <= 4)
        return ERR_ORDER;
    memcpy(&offset, u->pkt.data, 4);
    uint32_t len = u->pkt.len - 4u;

    // Our last ACK got lost and the PC sent the same packet again.
    if (offset < u->next && len == u->next - offset)
        return 0;
    if (offset != u->next || len > u->header.size - offset)
        return ERR_ORDER;
    // Only the last packet may have a length that is not a multiple of 8.
    if (len % 8 != 0 && offset + len != u->header.size)
        return ERR_ORDER;

    if (write_and_check(u->slot + IMAGE_OFFSET + offset, &u->pkt.data[4], len) != 0) {
        u->active = 0;      // can't write the same flash twice, so start over
        return ERR_FLASH;
    }
    u->next += len;
    return 0;
}

static int do_end(struct update *u)
{
    if (!u->active)
        return u->done ? 0 : ERR_ORDER;     // repeated END is fine
    if (u->next != u->header.size)
        return ERR_ORDER;

    u->active = 0;
    if (!hash_ok(&u->header, u->slot))
        return ERR_IMAGE;

    // Header goes last. This is the moment the new image becomes valid.
    // It only gets started after the record behind it is written too.
    if (write_and_check(u->slot, (const uint8_t *)&u->header, sizeof(u->header)) != 0)
        return ERR_FLASH;
    if (boot_new_image(u->slot) != 0)
        return ERR_FLASH;
    u->done = 1;
    return 0;
}

uint32_t update_byte(struct update *u, uint8_t byte, uint8_t reply[PACKET_MAX_SIZE])
{
    int got = packet_read(&u->reader, byte, &u->pkt);
    uint8_t err = 0;

    if (got == 0)
        return 0;
    if (got < 0) {
        err = ERR_PACKET;
        return packet_build(reply, NAK, &err, 1);
    }

    switch (u->pkt.type) {
    case CMD_HELLO: {
        uint32_t info[2] = { BOOTLOADER_VERSION, u->slot };
        u->hello = 1;
        return packet_build(reply, ACK, info, sizeof(info));
    }
    case CMD_BEGIN: err = do_begin(u); break;
    case CMD_DATA:  err = do_data(u);  break;
    case CMD_END:   err = do_end(u);   break;
    case CMD_BOOT:  u->reboot = 1;     break;
    default:        err = ERR_COMMAND; break;
    }

    if (err != 0)
        return packet_build(reply, NAK, &err, 1);
    return packet_build(reply, ACK, 0, 0);
}
