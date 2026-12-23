#ifndef MEMMAP_H
#define MEMMAP_H

// Flash layout for the STM32L476RG (1 MB, 2 KB pages). See docs/memory-map.md
#define FLASH_START    0x08000000u
#define FLASH_BYTES    0x00100000u
#define PAGE_SIZE      2048u

#define RECORDS        0x08008000u              // boot records, 2 pages
#define SLOT_A         0x08010000u
#define SLOT_B         0x08090000u
#define SLOT_SIZE      0x00070000u              // 448 KB
#define IMAGE_OFFSET   PAGE_SIZE                // header gets its own page
#define IMAGE_MAX      (SLOT_SIZE - IMAGE_OFFSET)

#endif
