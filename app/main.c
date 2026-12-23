// Test app: blinks the green LED and prints its version once a second.
// Fast blink = on trial, slow blink = confirmed.
#include <string.h>
#include "stm32l476xx.h"
#include "boot.h"
#include "memmap.h"
#include "uart.h"

#ifndef APP_VERSION
#define APP_VERSION "1"
#endif

#ifndef FREEZE
#define FREEZE 0        // 1 = get stuck after a second, to test the rollback
#endif

#define CONFIRM_MS 3000

extern void (*const vectors[])(void);   // the start of this image

static volatile uint32_t ms;

// If this runs at all, the bootloader set up the vector table correctly.
void SysTick_Handler(void)
{
    ms++;
}

static void print(const char *s)
{
    // To the PC, and to the ESP32 so it can tell if an update worked.
    uart_send(UART_PC, (const uint8_t *)s, strlen(s));
    uart_send(UART_ESP32, (const uint8_t *)s, strlen(s));
}

int main(void)
{
    uint32_t slot = (uint32_t)vectors - IMAGE_OFFSET;
    struct boot_state state;
    uint32_t last_blink = 0, last_print = 0;
    int checked = 0;

    clock_init();
    uart_init();
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 10)) | (1u << 10);   // PA5 output
    SysTick_Config(16000);                                      // every 1 ms
    boot_read(&state);

    while (1) {
        IWDG->KR = 0xAAAA;      // tell the watchdog we're alive

        if (FREEZE && ms > 1000)
            while (1) { }

        // Our self-check: 3 seconds without getting stuck. A real app would
        // also check its sensors and connections here.
        if (!checked && ms >= CONFIRM_MS) {
            checked = 1;
            if (state.trial != NONE && boot_confirm(slot) == 0) {
                state.trial = NONE;
                print("confirmed\r\n");
            }
        }

        if (ms - last_blink >= (state.trial != NONE ? 100 : 500)) {
            last_blink = ms;
            GPIOA->ODR ^= 1u << 5;
        }
        if (ms - last_print >= 1000) {
            last_print = ms;
            print("app version " APP_VERSION);
            print(slot == SLOT_A ? ", slot a" : ", slot b");
            print(state.trial != NONE ? ", on trial\r\n" : "\r\n");
        }
    }
}
