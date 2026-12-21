// Flash in PC memory with the same rules as the real one: erase whole pages,
// write 8 bytes at a time, and only once until the next erase.
#include <string.h>
#include "fake_flash.h"
#include "memmap.h"

static uint8_t mem[FLASH_BYTES];
static uint8_t written[FLASH_BYTES / 8];
static int ops, cut_at = -1, power = 1;

void fake_flash_reset(void)
{
    memset(mem, 0xFF, sizeof(mem));
    memset(written, 0, sizeof(written));
    ops = 0;
    cut_at = -1;
    power = 1;
}

void fake_flash_cut_after(int n) { cut_at = ops + n; }
void fake_flash_power_on(void)   { cut_at = -1; power = 1; }
int  fake_flash_ops(void)        { return ops; }
int  flash_read_failed(void)     { return 0; }

const uint8_t *flash_ptr(uint32_t addr) { return &mem[addr - FLASH_START]; }

int flash_erase_page(uint32_t addr)
{
    uint32_t at = addr - FLASH_START;

    if (!power || addr < SLOT_A || at >= FLASH_BYTES || at % PAGE_SIZE != 0)
        return -1;
    if (ops++ == cut_at) {              // only half the page got erased
        memset(&mem[at], 0xFF, PAGE_SIZE / 2);
        power = 0;
        return -1;
    }
    memset(&mem[at], 0xFF, PAGE_SIZE);
    memset(&written[at / 8], 0, PAGE_SIZE / 8);
    return 0;
}

int flash_write8(uint32_t addr, const uint8_t data[8])
{
    uint32_t at = addr - FLASH_START;

    if (!power || addr < SLOT_A || at >= FLASH_BYTES || at % 8 != 0 || written[at / 8])
        return -1;
    written[at / 8] = 1;
    if (ops++ == cut_at) {              // only half of it got written
        memcpy(&mem[at], data, 4);
        power = 0;
        return -1;
    }
    memcpy(&mem[at], data, 8);
    return 0;
}
