// PC tests for everything in common/. Run with: make test
#include <stdio.h>
#include <string.h>
#include "crc32.h"
#include "fake_flash.h"
#include "image.h"
#include "memmap.h"
#include "packet.h"
#include "update.h"

static int checks, fails;

#define CHECK(x) do { checks++; if (!(x)) { fails++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static struct update up;
static uint8_t image[5001];     // odd size on purpose

static struct image_header make_header(uint32_t size)
{
    struct image_header h = { IMAGE_MAGIC, 7, SLOT_A + IMAGE_OFFSET, size, 0, {0, 0}, 0 };
    h.image_crc = crc32(0, image, sizeof(image));
    h.header_crc = crc32(0, (uint8_t *)&h, sizeof(h) - 4);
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
    struct image_header h = make_header(sizeof(image));
    int err = cmd(CMD_BEGIN, &h, sizeof(h));

    for (uint32_t at = 0; at < sizeof(image) && err == 0; at += 256) {
        uint32_t left = sizeof(image) - at;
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
    CHECK(cmd(CMD_BEGIN, &h, 31) == ERR_HEADER);
    h.size++;                                               // damaged header
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_HEADER);
    h = make_header(IMAGE_MAX + 1);                         // too big
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_HEADER);
    h = make_header(0);
    CHECK(cmd(CMD_BEGIN, &h, sizeof(h)) == ERR_HEADER);
    h = make_header(sizeof(image));                         // built for slot B
    h.load_addr = SLOT_B + IMAGE_OFFSET;
    h.header_crc = crc32(0, (uint8_t *)&h, sizeof(h) - 4);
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
    CHECK(cmd(CMD_END, 0, 0) == ERR_CRC);
    CHECK(!image_ok(SLOT_A));
}

// Cut the power during every single flash operation of an update.
static void test_power_cuts(void)
{
    start();
    full_update();
    int before = fake_flash_ops();
    full_update();
    int total = fake_flash_ops() - before;

    for (int n = 0; n < total; n++) {
        start();
        CHECK(full_update() == 0);
        fake_flash_cut_after(n);
        CHECK(full_update() != 0);

        fake_flash_power_on();
        update_init(&up, SLOT_A);       // the bootloader restarts
        CHECK(!image_ok(SLOT_A));       // never run a partial image
        CHECK(full_update() == 0);      // and a new update still works
        CHECK(image_ok(SLOT_A));
    }
    printf("power cut at %d different points\n", total);
}

int main(void)
{
    for (uint32_t i = 0; i < sizeof(image); i++)
        image[i] = i * 7 + (i >> 8);

    test_crc();
    test_packets();
    test_good_update();
    test_bad_updates();
    test_power_cuts();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
