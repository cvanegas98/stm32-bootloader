// Only linked by tests/tear.mk. The normal bootloader has none of this.
//
// It resets the chip in the middle of writing a boot record, to leave half-written
// flash behind on purpose. Then it reports what the bootloader made of it.
//
// The linker's --wrap option sends calls to foo() here as __wrap_foo(). The
// original is still there as __real_foo().
#include <string.h>
#include "stm32l476xx.h"
#include "boot.h"
#include "flash.h"
#include "image.h"
#include "memmap.h"
#include "update.h"

#define CMD_REPORT   0x20
#define CMD_CONFIRM  0x21       // what the app in slot A would do
#define TEAR_VERSION 9000       // image version 9000 + n: reset n us into the write

// SRAM2 keeps its contents through a reset and startup.c doesn't clear it.
// Remembers where the cut write was and what it should have been.
struct note { uint32_t addr, low, high; };
#define NOTE ((volatile struct note *)0x10000000)

int __real_flash_write8(uint32_t addr, const uint8_t data[8]);
uint32_t __real_update_byte(struct update *u, uint8_t byte, uint8_t *reply);

static uint32_t would_start;    // image the bootloader picked, 0 if none

// Runs from RAM. The chip can't read code from a flash bank while writing to it,
// so in flash this would only get to the reset after the write had finished.
__attribute__((section(".ramcode"), noinline, long_call))
static void write_and_reset(uint32_t addr, uint32_t low, uint32_t high, uint32_t clocks)
{
    while (FLASH->SR & FLASH_SR_BSY) { }
    if (FLASH->CR & FLASH_CR_LOCK) {
        FLASH->KEYR = 0x45670123;
        FLASH->KEYR = 0xCDEF89AB;
    }
    FLASH->SR = 0xFFFF;                 // clear old flags
    FLASH->CR |= FLASH_CR_PG;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;     // turn on the clock counter
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    *(volatile uint32_t *)addr = low;
    __ISB();
    *(volatile uint32_t *)(addr + 4) = high;    // the write starts here
    DWT->CYCCNT = 0;
    while (DWT->CYCCNT < clocks) { }
    SCB->AIRCR = (0x5FAu << SCB_AIRCR_VECTKEY_Pos) | SCB_AIRCR_SYSRESETREQ_Msk;
    while (1) { }
}

int __wrap_flash_write8(uint32_t addr, const uint8_t data[8])
{
    static uint32_t slot;           // slot of the image that was just written
    uint32_t version, low, high;

    if (addr >= SLOT_A)
        slot = addr >= SLOT_B ? SLOT_B : SLOT_A;
    if (addr < SLOT_A && addr % 16 == 8 && slot != 0) {     // second half of a record
        memcpy(&version, flash_ptr(slot + 4), 4);
        if (version < TEAR_VERSION || version >= TEAR_VERSION + 1000)
            return __real_flash_write8(addr, data);
        memcpy(&low, data, 4);
        memcpy(&high, data + 4, 4);
        NOTE->addr = addr;
        NOTE->low = low;
        NOTE->high = high;
        write_and_reset(addr, low, high, (version - TEAR_VERSION) * 16);    // 16 MHz
    }
    return __real_flash_write8(addr, data);
}

// Don't really start the app, so the PC can still ask for a report.
void __wrap_jump_to_image(uint32_t image)
{
    would_start = image;
}

// Adds two commands. The report says what is in flash where the write was cut,
// what should be there, and which app the bootloader picked after the reset.
uint32_t __wrap_update_byte(struct update *u, uint8_t byte, uint8_t *reply)
{
    uint32_t len = __real_update_byte(u, byte, reply);

    if (len == 0 || reply[1] != NAK || reply[4] != ERR_COMMAND)
        return len;
    if (u->pkt.type == CMD_CONFIRM && boot_confirm(SLOT_A) == 0) {
        u->slot = boot_free_slot();
        return packet_build(reply, ACK, 0, 0);
    }
    if (u->pkt.type == CMD_REPORT) {
        uint32_t info[6] = { 0, would_start, 0, 0, NOTE->low, NOTE->high };
        if (NOTE->addr >= RECORDS && NOTE->addr < SLOT_A) {
            FLASH->ACR &= ~FLASH_ACR_DCEN;      // read the flash, not the cache
            FLASH->ACR |= FLASH_ACR_DCRST;
            flash_read_failed();
            memcpy(&info[2], flash_ptr(NOTE->addr), 8);
            info[0] = flash_read_failed();      // did that read cause the NMI?
            FLASH->ACR &= ~FLASH_ACR_DCRST;
            FLASH->ACR |= FLASH_ACR_DCEN;
        }
        return packet_build(reply, ACK, info, sizeof(info));
    }
    return len;
}
