// Only linked by tests/tear.mk. The normal bootloader has none of this.
//
// It resets the chip in the middle of the last header write, to leave half-written
// flash behind on purpose. Then it reports what the bootloader made of it.
//
// The linker's --wrap option sends calls to foo() here as __wrap_foo(). The
// original is still there as __real_foo().
#include <string.h>
#include "stm32l476xx.h"
#include "flash.h"
#include "image.h"
#include "memmap.h"
#include "update.h"

#define CMD_REPORT   0x20
#define TEAR_VERSION 9000       // image version 9000 + n: reset n us into the write
#define LAST_WRITE   (SLOT_A + sizeof(struct image_header) - 8)

int __real_flash_write8(uint32_t addr, const uint8_t data[8]);
int __real_flash_read_failed(void);
uint32_t __real_update_byte(struct update *u, uint8_t byte, uint8_t *reply);

static uint32_t saw_damage;     // the bootloader's image check hit the NMI
static uint32_t would_start;    // the image check passed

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
    uint32_t version, low, high;

    memcpy(&version, flash_ptr(SLOT_A + 4), 4);
    if (addr == LAST_WRITE && version >= TEAR_VERSION && version < TEAR_VERSION + 1000) {
        memcpy(&low, data, 4);
        memcpy(&high, data + 4, 4);
        write_and_reset(addr, low, high, (version - TEAR_VERSION) * 16);    // 16 MHz
    }
    return __real_flash_write8(addr, data);
}

int __wrap_flash_read_failed(void)
{
    int failed = __real_flash_read_failed();
    if (failed)
        saw_damage = 1;
    return failed;
}

// Don't really start the app, so the PC can still ask for a report.
void __wrap_jump_to_image(uint32_t image)
{
    (void)image;
    would_start = 1;
}

// Adds one command: report what the check after the last reset found.
uint32_t __wrap_update_byte(struct update *u, uint8_t byte, uint8_t *reply)
{
    uint32_t len = __real_update_byte(u, byte, reply);

    if (len > 0 && reply[1] == NAK && reply[4] == ERR_COMMAND && u->pkt.type == CMD_REPORT) {
        uint32_t info[4] = { saw_damage, would_start };
        memcpy(&info[2], flash_ptr(LAST_WRITE), 8);
        __real_flash_read_failed();     // that read may hit the damage again
        return packet_build(reply, ACK, info, sizeof(info));
    }
    return len;
}
