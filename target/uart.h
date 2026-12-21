#ifndef UART_H
#define UART_H

#include <stdint.h>

// USART2 on PA2/PA3, which the ST-LINK turns into a COM port. 115200 baud.
void clock_init(void);      // run from the 16 MHz internal clock (HSI16)
void uart_init(void);
void uart_send(const uint8_t *data, uint32_t len);
int  uart_receive(uint8_t *byte);   // returns 1 if a byte was waiting

#endif
