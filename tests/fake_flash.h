#ifndef FAKE_FLASH_H
#define FAKE_FLASH_H

#include "flash.h"

void fake_flash_reset(void);        // everything erased, power on
void fake_flash_cut_after(int n);   // power fails during operation n (0 = first)
void fake_flash_cut_weak(int n);    // same, but the write looks fine at first
void fake_flash_decay(void);        // and then it goes bad
void fake_flash_power_on(void);     // power is back, contents stay
void fake_flash_save(void);         // remember the contents
void fake_flash_restore(void);      // and go back to them
int  fake_flash_ops(void);          // erases + writes since the last reset

#endif
