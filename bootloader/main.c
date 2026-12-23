#include "stm32l476xx.h"
#include "boot.h"
#include "memmap.h"
#include "uart.h"
#include "update.h"

void jump_to_image(uint32_t image);

#define HELLO_WAIT_MS   500
#define PACKET_GAP_MS   50
#define GIVE_UP_MS      10000

static struct update up[UART_COUNT];     // one for each cable

// SysTick is only used as a 1 ms stopwatch here, with its interrupt off.
static void timer_init(void)
{
    SysTick->LOAD = 16000 - 1;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

static int ms_passed(void)
{
    return (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) != 0;
}

int main(void)
{
    uint8_t byte, reply[PACKET_MAX_SIZE];
    uint32_t waited = 0, quiet = 0;
    int active = -1;        // which cable said HELLO, -1 = none yet

    clock_init();
    uart_init();
    timer_init();
    for (int i = 0; i < UART_COUNT; i++)
        update_init(&up[i], boot_free_slot());

    while (1) {
        for (int i = 0; i < UART_COUNT; i++) {
            // Once one side says HELLO, ignore the other one.
            if ((active >= 0 && i != active) || !uart_receive(i, &byte))
                continue;
            quiet = 0;
            uint32_t len = update_byte(&up[i], byte, reply);
            if (len > 0)
                uart_send(i, reply, len);
            if (up[i].reboot)
                NVIC_SystemReset();
            if (up[i].hello)
                active = i;
        }

        if (ms_passed()) {
            // Line went quiet in the middle of a packet, so drop it.
            if (++quiet > PACKET_GAP_MS) {
                for (int i = 0; i < UART_COUNT; i++)
                    up[i].reader.count = 0;
            }

            // The other side disappeared during an update. Restart, so the old
            // app runs again.
            if (active >= 0 && quiet > GIVE_UP_MS)
                NVIC_SystemReset();

            // Nobody said HELLO: start an app. If there is none to trust, stay
            // in update mode.
            if (active < 0 && ++waited == HELLO_WAIT_MS) {
                uint32_t slot = boot_choose();
                if (slot != 0)
                    jump_to_image(slot + IMAGE_OFFSET);
            }
        }
    }
}
