// Test app: blinks the green LED and prints its version once a second.
#include <string.h>
#include "stm32l476xx.h"
#include "uart.h"

#ifndef APP_VERSION
#define APP_VERSION "1"
#endif

static volatile uint32_t ms;

// If this runs at all, the bootloader set up the vector table correctly.
void SysTick_Handler(void)
{
    ms++;
}

int main(void)
{
    const char *msg = "app version " APP_VERSION "\r\n";

    clock_init();
    uart_init();
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 10)) | (1u << 10);   // PA5 output
    SysTick_Config(16000);                                      // every 1 ms

    uint32_t last = 0;
    while (1) {
        if (ms - last >= 500) {
            last += 500;
            GPIOA->ODR ^= 1u << 5;
            if (GPIOA->ODR & (1u << 5))
                uart_send((const uint8_t *)msg, strlen(msg));
        }
    }
}
