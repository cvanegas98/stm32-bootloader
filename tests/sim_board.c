// Pretend board for testing send_image.py without hardware (Linux only).
// Makes a fake serial port, prints its name, and runs the real update code.
// Give it a number N to damage one byte out of every N it sends or receives.
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>
#include "fake_flash.h"
#include "image.h"
#include "memmap.h"
#include "update.h"

int main(int argc, char **argv)
{
    static struct update up;
    uint8_t byte, reply[PACKET_MAX_SIZE];
    unsigned every = argc > 1 ? atoi(argv[1]) : 0, count = 0;

    int fd = posix_openpt(O_RDWR | O_NOCTTY);
    grantpt(fd);
    unlockpt(fd);
    int keep = open(ptsname(fd), O_RDWR | O_NOCTTY);    // keeps the port alive
    struct termios t;
    tcgetattr(keep, &t);
    cfmakeraw(&t);
    tcsetattr(keep, TCSANOW, &t);
    printf("%s\n", ptsname(fd));
    fflush(stdout);

    fake_flash_reset();
    update_init(&up, SLOT_A);
    while (!up.reboot) {
        struct pollfd p = { fd, POLLIN, 0 };
        if (poll(&p, 1, 50) == 0) {     // quiet line, same as bootloader/main.c
            up.reader.count = 0;
            continue;
        }
        if (read(fd, &byte, 1) != 1)
            return 1;
        if (every && ++count % every == 0)
            byte ^= 0x10;
        uint32_t len = update_byte(&up, byte, reply);
        for (uint32_t i = 0; i < len; i++) {
            if (every && ++count % every == 0)
                reply[i] ^= 0x10;
        }
        if (len > 0 && write(fd, reply, len) != (ssize_t)len)
            return 1;
    }
    usleep(200000);     // let the PC read the last answer

    struct image_header h;
    __builtin_memcpy(&h, flash_ptr(SLOT_A), sizeof(h));
    printf("%s %u %08x\n", image_ok(SLOT_A) ? "valid" : "invalid", h.size, h.image_crc);
    return 0;
}
