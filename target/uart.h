#ifndef UART_H
#define UART_H

#include <stdint.h>

// Both run at 115200 baud.
enum {
    UART_PC,        // USART2 on PA2/PA3, which the ST-LINK turns into a COM port
    UART_ESP32,     // USART1 on PA9 (sends, pin D8) and PA10 (receives, pin D2)
    UART_COUNT
};

void clock_init(void);      // run from the 16 MHz internal clock (HSI16)
void uart_init(void);       // turns on both
void uart_send(int port, const uint8_t *data, uint32_t len);
int  uart_receive(int port, uint8_t *byte);     // returns 1 if a byte was waiting

#endif
