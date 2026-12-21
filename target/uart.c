#include "stm32l476xx.h"
#include "uart.h"

void clock_init(void)
{
    RCC->CR |= RCC_CR_HSION;
    while (!(RCC->CR & RCC_CR_HSIRDY)) { }
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) { }
}

void uart_init(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;
    (void)RCC->APB1ENR1;            // short wait for the clock to start

    // PA2 and PA3 to alternate function 7 (USART2)
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~0x0000FF00u) | 0x00007700u;
    GPIOA->PUPDR  = (GPIOA->PUPDR & ~(3u << 6)) | (1u << 6);     // PA3 pull-up
    GPIOA->MODER  = (GPIOA->MODER & ~(0xFu << 4)) | (0xAu << 4);

    USART2->BRR = (16000000 + 115200 / 2) / 115200;     // rounded
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

void uart_send(const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        while (!(USART2->ISR & USART_ISR_TXE)) { }
        USART2->TDR = data[i];
    }
    while (!(USART2->ISR & USART_ISR_TC)) { }   // last bit is on the wire
}

int uart_receive(uint8_t *byte)
{
    if (USART2->ISR & USART_ISR_ORE)
        USART2->ICR = USART_ICR_ORECF;  // missed a byte, the CRC will notice
    if (!(USART2->ISR & USART_ISR_RXNE))
        return 0;
    *byte = USART2->RDR;
    return 1;
}
