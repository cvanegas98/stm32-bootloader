#ifndef FAKE_FLASH_H
#define FAKE_FLASH_H

#include "flash.h"

void fake_flash_reset(void);        // everything erased, power on
void fake_flash_cut_after(int n);   // power fails during operation n (0 = first)
void fake_flash_power_on(void);     // power is back, contents stay
int  fake_flash_ops(void);          // erases + writes since the last reset

#endif
