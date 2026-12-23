#include "stm32l476xx.h"

// Hands the chip to the app, looking as close to a fresh reset as we can.
void jump_to_image(uint32_t image)
{
    const uint32_t *vectors = (const uint32_t *)image;
    uint32_t stack = vectors[0];
    uint32_t entry = vectors[1];

    // 1. Turn off everything the bootloader used.
    __disable_irq();
    SysTick->CTRL = 0;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
    RCC->APB1RSTR1 |= RCC_APB1RSTR1_USART2RST;
    RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_USART2RST;
    RCC->APB2RSTR |= RCC_APB2RSTR_USART1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_USART1RST;
    RCC->AHB2RSTR |= RCC_AHB2RSTR_GPIOARST;
    RCC->AHB2RSTR &= ~RCC_AHB2RSTR_GPIOARST;
    RCC->APB1ENR1 &= ~RCC_APB1ENR1_USART2EN;
    RCC->APB2ENR &= ~RCC_APB2ENR_USART1EN;
    RCC->AHB2ENR &= ~RCC_AHB2ENR_GPIOAEN;

    // 2. Start the watchdog. The app has to reset it at least every 4 seconds,
    // or the chip restarts. Only a reset can turn it off again.
    IWDG->KR = 0xCCCC;                  // start
    IWDG->KR = 0x5555;                  // unlock the settings
    IWDG->PR = 4;                       // 32 kHz / 64 = 500 counts per second
    IWDG->RLR = 2000;
    while (IWDG->SR) { }
    IWDG->KR = 0xAAAA;                  // begin a full 4 seconds

    // 3. Back to the 4 MHz clock the chip has after reset.
    RCC->CFGR &= ~RCC_CFGR_SW;
    while (RCC->CFGR & RCC_CFGR_SWS) { }
    RCC->CR &= ~RCC_CR_HSION;

    // 4. Interrupts now use the app's vector table.
    SCB->VTOR = image;
    __DSB();

    // 5. Load the app's stack pointer and go. In assembly, because C code
    // can't safely keep running after its stack moves.
    __ASM volatile(
        "msr msp, %0 \n"
        "cpsie i     \n"
        "isb         \n"
        "bx %1       \n"
        : : "r"(stack), "r"(entry));
    __builtin_unreachable();
}
