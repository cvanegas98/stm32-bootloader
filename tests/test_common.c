// PC tests for everything in common/. Run with: make test
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "boot.h"
#include "crc32.h"
#include "fake_flash.h"
#include "image.h"
#include "memmap.h"
#include "monocypher-ed25519.h"
#include "packet.h"
#include "update.h"

static int checks, fails;

#define CHECK(x) do { checks++; if (!(x)) { fails++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static struct update up;
static uint8_t image[5001];     // odd size on purpose
static uint32_t image_size = sizeof(image);
static uint32_t version = 7;

// Signs a header. The private key is 32 bytes with this value, and only 1
// matches the public key in test_key.c.
static void sign(struct image_header *h, uint8_t key_byte)
{
    uint8_t seed[32], private_key[64], pub[32];

    memset(seed, key_byte, sizeof(seed));
    crypto_ed25519_key_pair(private_key, pub, seed);
    crypto_ed25519_sign(h->signature, private_key, (uint8_t *)h,
                        offsetof(struct image_header, signature));
    h->header_crc = crc32(0, (uint8_t *)h, sizeof(*h) - 4);
}

static struct image_header make_header(uint32_t size)
{
    struct image_header h = { IMAGE_MAGIC, version, up.slot + IMAGE_OFFSET, size, {0}, {0}, 0 };
    crypto_sha512(h.hash, image, image_size);
    sign(&h, 1);
    return h;
}

// Sends one command. Returns 0 for ACK, the reason for NAK, -1 for no answer.
static int cmd(uint8_t type, const void *data, uint16_t len)
{
    uint8_t out[PACKET_MAX_SIZE], reply[PACKET_MAX_SIZE];
    uint32_t n = packet_build(out, type, data, len), got = 0;

    for (uint32_t i = 0; i < n; i++)
        got = update_byte(&up, out[i], reply);
    if (got == 0)
        return -1;
    return reply[1] == ACK ? 0 : reply[4];
}

static int send_data(uint32_t offset, uint32_t len)
{
    uint8_t d[PACKET_MAX_DATA];
    memcpy(d, &offset, 4);
    memcpy(&d[4], &image[offset], len);
    return cmd(CMD_DATA, d, len + 4);
}

// A whole update. Returns 0 or the first error.
static int full_update(void)
{
    struct image_header h = make_header(image_size);
    int err = cmd(CMD_BEGIN, &h, sizeof(h));

    for (uint32_t at = 0; at < image_size && err == 0; at += 256) {
        uint32_t left = image_size - at;
        err = send_data(at, left < 256 ? left : 256);
    }
    return err ? err : cmd(CMD_END, 0, 0);
}

static void start(void)
{
    fake_flash_reset();
    update_init(&up, SLOT_A);
}

static void test_crc(void)
{
    const uint8_t *s = (const uint8_t *)"123456789";
    CHECK(crc32(0, s, 9) == 0xCBF43926);                // standard check value
    CHECK(crc32(crc32(0, s, 4), s + 4, 5) == 0xCBF43926);
}

static void test_packets(void)
{
    struct packet_reader r = { .count = 0 };
    struct packet p;
    uint8_t out[PACKET_MAX_SIZE], big[PACKET_MAX_DATA];
    memset(big, 0xA5, sizeof(big));     // data that looks like start bytes
    uint32_t n = packet_build(out, CMD_DATA, big, sizeof(big));

    CHECK(packet_read(&r, 0x00, &p) == 0);      // junk before a packet
    for (uint32_t i = 0; i < n - 1; i++)
        CHECK(packet_read(&r, out[i], &p) == 0);
    CHECK(packet_read(&r, out[n - 1], &p) == 1);
    CHECK(p.type == CMD_DATA && p.len == sizeof(big) && memcmp(p.data, big, p.len) == 0);

    // Flip every bit of a small packet. None of them may be accepted.
    n = packet_build(out, CMD_HELLO, "hi", 2);
    for (uint32_t bit = 0; bit < n * 8; bit++) {
        int accepted = 0;
        r.count = 0;
        out[bit / 8] ^= 1 << (bit % 8);
        for (uint32_t i = 0; i < n; i++)
            accepted |= packet_read(&r, out[i], &p) == 1;
        out[bit / 8] ^= 1 << (bit % 8);
        CHECK(!accepted);
    }
}

static void test_good_update(void)
{
    start();
    CHECK(!image_ok(SLOT_A));                   // empty flash
    CHECK(cmd(CMD_HELLO, 0, 0) == 0 && up.hello);
    CHECK(full_update() == 0);
    CHECK(image_ok(SLOT_A));
    CHECK(memcmp(flash_ptr(SLOT_A + IMAGE_OFFSET), image, sizeof(image)) == 0);
    CHECK(cmd(CMD_END, 0, 0) == 0);             // END sent twice
    CHECK(full_update() == 0);                  // over the top of the old one
    CHECK(cmd(CMD_BOOT, 0, 0) == 0 && up.reboot);
}

static void test_bad_updates(void)
{
    start();
    struct image_header h = make_header(sizeof(image));

    CHECK(cmd(99, 0, 0) == ERR_COMMAND);
    CHECK(send_data(0, 8) == ERR_ORDER);                    // no BEGIN yet
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h) - 1) == ERR_HEADER);
    h.size++;                                               // damaged header
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_HEADER);
    h = make_header(IMAGE_MAX + 1);                         // too big
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_HEADER);
    h = make_header(0);
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_HEADER);
    h = make_header(sizeof(image));                         // built for slot B
    h.load_addr = SLOT_B + IMAGE_OFFSET;
    sign(&h, 1);
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_HEADER);
    CHECK(fake_flash_ops() == 0);                           // nothing touched

    h = make_header(sizeof(image));
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == 0);
    CHECK(send_data(256, 256) == ERR_ORDER);                // skipped one
    CHECK(send_data(0, 13) == ERR_ORDER);                   // not a multiple of 8
    CHECK(send_data(0, 256) == 0);
    CHECK(send_data(0, 256) == 0);                          // sent again
    CHECK(up.next == 256);
    CHECK(cmd(CMD_END, 0, 0) == ERR_ORDER);                 // not finished
    CHECK(!image_ok(SLOT_A));

    // One wrong byte inside an otherwise good transfer
    h = make_header(sizeof(image));
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == 0);
    image[300] ^= 1;
    for (uint32_t at = 0; at < sizeof(image); at += 256)
        send_data(at, sizeof(image) - at < 256 ? sizeof(image) - at : 256);
    image[300] ^= 1;
    CHECK(cmd(CMD_END, 0, 0) == ERR_IMAGE);
    CHECK(!image_ok(SLOT_A));
}

// The chip restarts. Returns the slot it would start.
static uint32_t reset(void)
{
    fake_flash_power_on();
    update_init(&up, boot_free_slot());
    return boot_choose();
}

static void put_header(const struct image_header *h)
{
    uint8_t padded[152];        // flash is written 8 bytes at a time

    memset(padded, 0xFF, sizeof(padded));
    memcpy(padded, h, sizeof(*h));
    flash_erase_page(up.slot);
    for (uint32_t i = 0; i < sizeof(padded); i += 8)
        flash_write8(up.slot + i, &padded[i]);
}

// Someone without the private key tries to get their app started.
static void test_signatures(void)
{
    start();
    struct image_header good = make_header(sizeof(image)), h;

    // Change any bit of what is signed, and fix the CRC so it looks undamaged.
    int accepted = 0;
    for (uint32_t bit = 0; bit < offsetof(struct image_header, header_crc) * 8; bit++) {
        h = good;
        ((uint8_t *)&h)[bit / 8] ^= 1 << (bit % 8);
        h.header_crc = crc32(0, (uint8_t *)&h, sizeof(h) - 4);
        accepted += cmd(CMD_BEGIN, &h, sizeof(h)) == 0;
    }
    CHECK(accepted == 0);

    h = good;
    sign(&h, 2);                                            // somebody else's key
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_SIGNATURE);
    memset(h.signature, 0, sizeof(h.signature));            // no signature
    h.header_crc = crc32(0, (uint8_t *)&h, sizeof(h) - 4);
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_SIGNATURE);
    CHECK(fake_flash_ops() == 0);                           // nothing was erased

    // Written straight into flash with a programmer, going around the update.
    h = good;
    sign(&h, 2);
    CHECK(full_update() == 0 && image_ok(SLOT_A));
    put_header(&good);
    CHECK(image_ok(SLOT_A));
    put_header(&h);
    CHECK(!image_ok(SLOT_A));
    CHECK(reset() == 0);

    // The real signed header, but part of the app was changed in flash.
    put_header(&good);
    CHECK(image_ok(SLOT_A));
    flash_erase_page(SLOT_A + IMAGE_OFFSET);
    CHECK(!image_ok(SLOT_A));
}

// Get to a normal state: a confirmed app in slot A, slot B free.
static void start_with_good_a(void)
{
    start();
    full_update();
    reset();
    boot_confirm(SLOT_A);
    reset();
}

static void test_rollback(void)
{
    start();
    CHECK(reset() == 0);                    // nothing to run
    CHECK(full_update() == 0);
    CHECK(reset() == SLOT_A);               // on trial
    CHECK(boot_free_slot() == SLOT_A);
    CHECK(boot_confirm(SLOT_A) == 0);
    for (int i = 0; i < 10; i++)
        CHECK(reset() == SLOT_A);           // no limit once it's confirmed
    CHECK(boot_free_slot() == SLOT_B);

    // A new app in B that never confirms gets 3 tries, then back to A.
    CHECK(full_update() == 0);
    for (int i = 0; i < MAX_TRIES; i++)
        CHECK(reset() == SLOT_B);
    for (int i = 0; i < 10; i++)
        CHECK(reset() == SLOT_A);
    CHECK(boot_free_slot() == SLOT_B);      // the bad one gets replaced

    // One that confirms on its last try stays, and A becomes free.
    CHECK(full_update() == 0);
    for (int i = 0; i < MAX_TRIES; i++)
        CHECK(reset() == SLOT_B);
    CHECK(boot_confirm(SLOT_B) == 0);
    CHECK(reset() == SLOT_B);
    CHECK(boot_free_slot() == SLOT_A);

    // Starting an update takes back the trust in a trial app.
    CHECK(full_update() == 0);
    CHECK(reset() == SLOT_A);
    struct image_header h = make_header(sizeof(image));
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == 0);
    CHECK(reset() == SLOT_B);

    // A complete image with no records gets a trial (written by ST-LINK).
    start();
    full_update();
    flash_erase_page(RECORDS);
    flash_erase_page(RECORDS + PAGE_SIZE);
    for (int i = 0; i < MAX_TRIES; i++)
        CHECK(reset() == SLOT_A);
    CHECK(reset() == 0);
}

// An old app with a real signature. It may have a problem that was fixed since.
static void test_old_versions(void)
{
    start_with_good_a();                    // version 7
    int ops = fake_flash_ops();
    version = 6;
    CHECK(full_update() == ERR_OLD);
    CHECK(fake_flash_ops() == ops);         // nothing was erased
    version = 7;
    CHECK(full_update() == 0);              // the same version is fine

    // Version 8 never confirms, so 7 comes back and still counts.
    version = 8;
    CHECK(full_update() == 0);
    for (int i = 0; i < MAX_TRIES; i++)
        CHECK(reset() == SLOT_B);
    CHECK(reset() == SLOT_A);
    version = 7;
    CHECK(full_update() == 0);

    // This time 8 confirms, and 7 is too old from then on.
    version = 8;
    CHECK(full_update() == 0);
    CHECK(reset() == SLOT_B);
    CHECK(boot_confirm(SLOT_B) == 0);
    CHECK(reset() == SLOT_B);
    version = 7;
    CHECK(full_update() == ERR_OLD);
    CHECK(reset() == SLOT_B);               // 8 still runs

    // If the good app gets damaged, the board can still be rescued.
    flash_erase_page(SLOT_B);
    CHECK(full_update() == 0);
    CHECK(reset() == SLOT_A);
}

// B confirms itself on its last try, but that write was cut short and goes bad
// later. By then an update has erased A, so B has to be trusted some other way.
static void test_weak_confirm(void)
{
    start_with_good_a();
    CHECK(full_update() == 0);
    for (int i = 0; i < MAX_TRIES; i++)
        CHECK(reset() == SLOT_B);
    fake_flash_cut_weak(1);                 // second half of the record
    boot_confirm(SLOT_B);
    CHECK(reset() == SLOT_B);

    struct image_header h = make_header(sizeof(image));
    CHECK(h.load_addr == SLOT_A + IMAGE_OFFSET);
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == 0);
    fake_flash_decay();
    for (int i = 0; i < 5; i++)
        CHECK(reset() == SLOT_B);
}

// One update from A to B, then a restart. Stops where the power is cut.
// Returns 1 if the app in B got to confirm itself.
static int update_and_confirm(void)
{
    if (full_update() != 0)
        return 0;
    update_init(&up, boot_free_slot());
    return boot_choose() == SLOT_B && boot_confirm(SLOT_B) == 0;
}

// Cut the power during every flash operation, from the first erase until the
// new app is confirmed. "used" is how many records are already in the flash, so
// that changing to the other record page gets cut too.
static void test_power_cuts(int weak)
{
    int cuts = 0;

    image_size = 601;
    for (int used = 0; used < 260; used++) {
        if (used % 128 > 2 && used % 128 < 118)
            continue;               // nowhere near the end of a page
        start_with_good_a();
        for (int i = 0; i < used; i++)
            boot_cancel_trial();
        fake_flash_save();
        for (int n = 0; ; n++) {
            fake_flash_restore();
            update_init(&up, boot_free_slot());
            if (weak)
                fake_flash_cut_weak(n);
            else
                fake_flash_cut_after(n);
            if (update_and_confirm())
                break;              // n is past the last operation
            cuts++;

            uint32_t slot = reset();
            CHECK(slot != 0 && image_ok(slot));     // always something to run
            fake_flash_decay();
            // The app never confirms from here on. Slot A must still be there,
            // unless B had already been confirmed.
            for (int i = 0; i < 5; i++) {
                slot = reset();
                CHECK(slot != 0 && image_ok(slot));
            }
            CHECK(full_update() == 0);              // and updates still work
            CHECK(reset() == up.slot);
        }
    }
    printf("%d power cuts%s\n", cuts, weak ? ", with the cut write going bad later" : "");
}

int main(void)
{
    for (uint32_t i = 0; i < sizeof(image); i++)
        image[i] = i * 7 + (i >> 8);

    test_crc();
    test_packets();
    test_good_update();
    test_bad_updates();
    test_signatures();
    test_rollback();
    test_old_versions();
    test_weak_confirm();
    test_power_cuts(0);
    test_power_cuts(1);
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
