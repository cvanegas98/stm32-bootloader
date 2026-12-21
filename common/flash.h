#ifndef FLASH_H
#define FLASH_H

#include <stdint.h>

// target/flash.c talks to the real chip, tests/fake_flash.c is a copy in PC
// memory. Everything else only uses these functions, so it runs on both.

// Both return 0 if it worked, -1 if not.
int flash_erase_page(uint32_t addr);
int flash_write8(uint32_t addr, const uint8_t data[8]);

// Pointer for reading the flash at this address.
const uint8_t *flash_ptr(uint32_t addr);

// Returns 1 if a read hit damaged flash since the last call, then clears it.
int flash_read_failed(void);

#endif
