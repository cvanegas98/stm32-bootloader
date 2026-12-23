// Flash in PC memory with the same rules as the real one: erase whole pages,
// write 8 bytes at a time, and only once until the next erase.
#include <string.h>
#include "fake_flash.h"
#include "memmap.h"

static uint8_t mem[FLASH_BYTES];
static uint8_t written[FLASH_BYTES / 8];
static int ops, cut_at = -1, power = 1, weak;
static uint8_t *weak_write;         // finished too early, may go bad later

void fake_flash_reset(void)
{
    memset(mem, 0xFF, sizeof(mem));
    memset(written, 0, sizeof(written));
    ops = 0;
    weak_write = 0;
    cut_at = -1;
    power = 1;
}

void fake_flash_cut_after(int n) { cut_at = ops + n; weak = 0; }
void fake_flash_cut_weak(int n)  { cut_at = ops + n; weak = 1; }
void fake_flash_power_on(void)   { cut_at = -1; power = 1; }
int  fake_flash_ops(void)        { return ops; }
int  flash_read_failed(void)     { return 0; }

const uint8_t *flash_ptr(uint32_t addr) { return &mem[addr - FLASH_START]; }

static uint8_t saved_mem[FLASH_BYTES], saved_written[FLASH_BYTES / 8];

void fake_flash_save(void)
{
    memcpy(saved_mem, mem, sizeof(mem));
    memcpy(saved_written, written, sizeof(written));
}

void fake_flash_restore(void)
{
    memcpy(mem, saved_mem, sizeof(mem));
    memcpy(written, saved_written, sizeof(written));
    weak_write = 0;
    fake_flash_power_on();
}

void fake_flash_decay(void)
{
    if (weak_write)
        weak_write[7] ^= 0x10;
    weak_write = 0;
}

int flash_erase_page(uint32_t addr)
{
    uint32_t at = addr - FLASH_START;

    if (!power || addr < RECORDS || at >= FLASH_BYTES || at % PAGE_SIZE != 0)
        return -1;
    if (ops++ == cut_at) {              // only half the page got erased
        memset(&mem[at], 0xFF, PAGE_SIZE / 2);
        power = 0;
        return -1;
    }
    memset(&mem[at], 0xFF, PAGE_SIZE);
    if (weak_write >= &mem[at] && weak_write < &mem[at] + PAGE_SIZE)
        weak_write = 0;
    memset(&written[at / 8], 0, PAGE_SIZE / 8);
    return 0;
}

int flash_write8(uint32_t addr, const uint8_t data[8])
{
    uint32_t at = addr - FLASH_START;

    if (!power || addr < RECORDS || at >= FLASH_BYTES || at % 8 != 0 || written[at / 8])
        return -1;
    written[at / 8] = 1;
    if (ops++ == cut_at) {              // only half of it got written
        memcpy(&mem[at], data, weak ? 8 : 4);
        weak_write = weak ? &mem[at] : 0;
        power = 0;
        return -1;
    }
    memcpy(&mem[at], data, 8);
    return 0;
}
