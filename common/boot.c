#include <string.h>
#include "boot.h"
#include "crc32.h"
#include "flash.h"
#include "image.h"
#include "memmap.h"

// 16 bytes, so two flash writes. The CRC is in the second one, which means a
// record only counts once it's completely written.
struct record {
    uint32_t seq;           // goes up by 1 every time, highest is newest
    struct boot_state state;
    uint8_t  unused[5];
    uint32_t crc;
};

#define PER_PAGE (PAGE_SIZE / sizeof(struct record))    // 128

static uint32_t record_addr(int page, uint32_t i)
{
    return RECORDS + page * PAGE_SIZE + i * sizeof(struct record);
}

static uint32_t slot_addr(uint8_t slot)
{
    return slot == A ? SLOT_A : SLOT_B;
}

static int load(uint32_t addr, struct record *r)
{
    flash_read_failed();        // clear any old error
    memcpy(r, flash_ptr(addr), sizeof(*r));
    return !flash_read_failed();
}

static int record_ok(uint32_t addr, struct record *r)
{
    return load(addr, r) && r->crc == crc32(0, (uint8_t *)r, sizeof(*r) - 4) &&
           r->state.good <= B && r->state.trial <= B;
}

static int is_blank(uint32_t addr)
{
    struct record r, blank;
    memset(&blank, 0xFF, sizeof(blank));
    return load(addr, &r) && memcmp(&r, &blank, sizeof(r)) == 0;
}

// Finds the newest good record. Returns 0 if there isn't one.
static int find_newest(struct record *newest, int *page, uint32_t *index)
{
    struct record r;
    int found = 0;

    for (int p = 0; p < 2; p++) {
        for (uint32_t i = 0; i < PER_PAGE; i++) {
            if (record_ok(record_addr(p, i), &r) && (!found || r.seq > newest->seq)) {
                *newest = r;
                *page = p;
                *index = i;
                found = 1;
            }
        }
    }
    return found;
}

static int write_record(uint32_t addr, const struct record *r)
{
    struct record check;

    if (flash_write8(addr, (const uint8_t *)r) != 0 ||
        flash_write8(addr + 8, (const uint8_t *)r + 8) != 0)
        return -1;
    return record_ok(addr, &check) && memcmp(&check, r, sizeof(check)) == 0 ? 0 : -1;
}

int boot_read(struct boot_state *s)
{
    struct record r;
    int page;
    uint32_t i;

    memset(s, 0, sizeof(*s));
    if (!find_newest(&r, &page, &i))
        return 0;
    *s = r.state;
    return 1;
}

int boot_write(struct boot_state s)
{
    struct record newest, r;
    int page = 1;               // no records yet: act like page 1 is full
    uint32_t i = PER_PAGE - 1, seq = 0;

    if (find_newest(&newest, &page, &i))
        seq = newest.seq;
    memset(&r, 0, sizeof(r));
    r.seq = seq + 1;
    r.state = s;
    r.crc = crc32(0, (uint8_t *)&r, sizeof(r) - 4);

    // Use the next empty place. Half-written ones are skipped.
    for (i++; i < PER_PAGE; i++) {
        if (is_blank(record_addr(page, i)) && write_record(record_addr(page, i), &r) == 0)
            return 0;
    }

    // Page is full, so start over in the other one. This page is not erased
    // until the other one is full too, so the older records stay as a backup.
    page = !page;
    if (flash_erase_page(record_addr(page, 0)) != 0)
        return -1;
    return write_record(record_addr(page, 0), &r);
}

uint32_t boot_choose(void)
{
    struct boot_state s;

    if (!boot_read(&s)) {
        // Brand new board: give any complete image a trial.
        if (image_ok(SLOT_A))
            s.trial = A;
        else if (image_ok(SLOT_B))
            s.trial = B;
    }

    if (s.trial != NONE) {
        if (s.tries < MAX_TRIES && image_ok(slot_addr(s.trial))) {
            s.tries++;
            // Count the try before starting it. If we can't, don't start it,
            // or a bad app could be tried forever.
            if (boot_write(s) == 0)
                return slot_addr(s.trial);
        }
        s.trial = NONE;         // roll back
        s.tries = 0;
        boot_write(s);
    }

    if (s.good != NONE && image_ok(slot_addr(s.good)))
        return slot_addr(s.good);
    return 0;
}

uint32_t boot_free_slot(void)
{
    struct boot_state s;
    boot_read(&s);
    return s.good == A ? SLOT_B : SLOT_A;
}

// The version of the good app. A new app only raises this once it has confirmed
// itself, so rolling back from a bad update still works.
uint32_t boot_min_version(void)
{
    struct boot_state s;
    struct image_header h;

    if (!boot_read(&s) || s.good == NONE)
        return 0;               // no good app yet, so anything is fine
    flash_read_failed();        // clear any old error
    memcpy(&h, flash_ptr(slot_addr(s.good)), sizeof(h));
    if (flash_read_failed() || !header_ok(&h, slot_addr(s.good)))
        return 0;
    return h.version;
}

int boot_new_image(uint32_t slot)
{
    struct boot_state s;
    boot_read(&s);
    s.trial = slot == SLOT_A ? A : B;
    s.tries = 0;
    return boot_write(s);
}

int boot_cancel_trial(void)
{
    struct boot_state s;
    boot_read(&s);
    s.trial = NONE;
    s.tries = 0;
    return boot_write(s);
}

int boot_confirm(uint32_t slot)
{
    struct boot_state s;
    uint8_t me = slot == SLOT_A ? A : B;

    boot_read(&s);
    if (s.good == me && s.trial == NONE)
        return 0;               // already done
    s.good = me;
    s.trial = NONE;
    s.tries = 0;
    return boot_write(s);
}
