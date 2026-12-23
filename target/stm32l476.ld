/* Used by the bootloader and the app. The Makefile passes in START and
   LENGTH_MAX, so the same script works for every region of flash. */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = START,      LENGTH = LENGTH_MAX
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 96K
}

_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
    .text : {
        KEEP(*(.vectors))       /* must be first */
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .ARM.exidx : { *(.ARM.exidx*) } > FLASH

    /* Lives in RAM, but its starting values are stored in flash. */
    .data : {
        . = ALIGN(4);
        _sdata = .;
        *(.data*)
        *(.ramcode*)            /* functions that have to run from RAM */
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH
    _sidata = LOADADDR(.data);

    .bss (NOLOAD) : {
        . = ALIGN(4);
        _sbss = .;
        *(.bss*) *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM
}
