#include "stm32l476xx.h"
#include "boot.h"
#include "memmap.h"
#include "uart.h"
#include "update.h"

void jump_to_image(uint32_t image);

#define HELLO_WAIT_MS   500
#define PACKET_GAP_MS   50

static struct update up;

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

    clock_init();
    uart_init();
    timer_init();
    update_init(&up, boot_free_slot());

    while (1) {
        if (uart_receive(&byte)) {
            quiet = 0;
            uint32_t len = update_byte(&up, byte, reply);
            if (len > 0)
                uart_send(reply, len);
            if (up.reboot)
                NVIC_SystemReset();
        }

        if (ms_passed()) {
            // Line went quiet in the middle of a packet, so drop it.
            if (++quiet > PACKET_GAP_MS)
                up.reader.count = 0;

            // No PC around: start an app. If there is none to trust, stay in
            // update mode.
            if (!up.hello && ++waited == HELLO_WAIT_MS) {
                uint32_t slot = boot_choose();
                if (slot != 0)
                    jump_to_image(slot + IMAGE_OFFSET);
            }
        }
    }
}
