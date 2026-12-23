#include "stm32l476xx.h"
#include "flash.h"
#include "memmap.h"

#define FLASH_ERRORS (FLASH_SR_OPERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR | \
                      FLASH_SR_PGAERR | FLASH_SR_SIZERR | FLASH_SR_PGSERR | \
                      FLASH_SR_MISERR | FLASH_SR_FASTERR)

static volatile int read_failed;

// Reading a half-written double word causes an NMI. Clear it and remember it.
void NMI_Handler(void)
{
    if (FLASH->ECCR & FLASH_ECCR_ECCD) {
        FLASH->ECCR |= FLASH_ECCR_ECCD;     // cleared by writing a 1
        read_failed = 1;
        return;
    }
    while (1) { }
}

int flash_read_failed(void)
{
    int failed = read_failed;
    read_failed = 0;
    return failed;
}

const uint8_t *flash_ptr(uint32_t addr)
{
    return (const uint8_t *)addr;
}

static void begin(void)
{
    while (FLASH->SR & FLASH_SR_BSY) { }
    if (FLASH->CR & FLASH_CR_LOCK) {
        FLASH->KEYR = 0x45670123;
        FLASH->KEYR = 0xCDEF89AB;
    }
    FLASH->SR = FLASH_ERRORS | FLASH_SR_EOP;    // clear old flags
    FLASH->ACR &= ~FLASH_ACR_DCEN;              // no stale data in the cache
}

static int finish(void)
{
    while (FLASH->SR & FLASH_SR_BSY) { }
    int failed = (FLASH->SR & FLASH_ERRORS) != 0;

    FLASH->CR &= ~(FLASH_CR_PG | FLASH_CR_PER | FLASH_CR_PNB | FLASH_CR_BKER);
    FLASH->CR |= FLASH_CR_LOCK;
    FLASH->ACR |= FLASH_ACR_DCRST;
    FLASH->ACR &= ~FLASH_ACR_DCRST;
    FLASH->ACR |= FLASH_ACR_DCEN;
    return failed ? -1 : 0;
}

int flash_erase_page(uint32_t addr)
{
    uint32_t page = (addr - FLASH_START) / PAGE_SIZE;   // 0 to 511

    if (addr < RECORDS || addr >= FLASH_START + FLASH_BYTES)
        return -1;                          // never erase the bootloader

    begin();
    uint32_t cr = FLASH_CR_PER | ((page % 256) << FLASH_CR_PNB_Pos);
    if (page >= 256)
        cr |= FLASH_CR_BKER;                // second bank
    FLASH->CR = cr;
    FLASH->CR = cr | FLASH_CR_STRT;
    return finish();
}

int flash_write8(uint32_t addr, const uint8_t data[8])
{
    uint32_t low  = data[0] | data[1] << 8 | data[2] << 16 | (uint32_t)data[3] << 24;
    uint32_t high = data[4] | data[5] << 8 | data[6] << 16 | (uint32_t)data[7] << 24;

    if (addr < RECORDS || addr >= FLASH_START + FLASH_BYTES || addr % 8 != 0)
        return -1;

    begin();
    FLASH->CR |= FLASH_CR_PG;
    *(volatile uint32_t *)addr = low;
    __ISB();
    *(volatile uint32_t *)(addr + 4) = high;    // the write starts here
    return finish();
}
