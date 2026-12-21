// Runs before main. The chip loads the stack pointer from vectors[0] and
// jumps to vectors[1].
#include <stdint.h>

// These come from the linker script.
extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;

int main(void);

void Reset_Handler(void)
{
    uint32_t *src = &_sidata;

    for (uint32_t *dst = &_sdata; dst < &_edata; )  // starting values to RAM
        *dst++ = *src++;
    for (uint32_t *dst = &_sbss; dst < &_ebss; )    // zero the rest
        *dst++ = 0;

    main();
    while (1) { }
}

void Default_Handler(void)
{
    while (1) { }
}

// "weak" means a normal function with the same name replaces it.
void NMI_Handler(void)       __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void)   __attribute__((weak, alias("Default_Handler")));

// Only the 16 core entries. Peripheral interrupts go after these when we
// start using them.
__attribute__((section(".vectors"), used))
void (*const vectors[16])(void) = {
    (void (*)(void))&_estack,
    Reset_Handler,
    NMI_Handler,
    HardFault_Handler,
    Default_Handler,    // MemManage
    Default_Handler,    // BusFault
    Default_Handler,    // UsageFault
    0, 0, 0, 0,
    Default_Handler,    // SVCall
    Default_Handler,    // DebugMon
    0,
    Default_Handler,    // PendSV
    SysTick_Handler,
};
