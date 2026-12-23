#include "stm32l476xx.h"
#include "uart.h"

static USART_TypeDef *const uarts[UART_COUNT] = { USART2, USART1 };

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
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    (void)RCC->APB2ENR;             // short wait for the clock to start

    // PA2 and PA3 to alternate function 7 (USART2)
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~0x0000FF00u) | 0x00007700u;
    GPIOA->PUPDR  = (GPIOA->PUPDR & ~(3u << 6)) | (1u << 6);     // PA3 pull-up
    GPIOA->MODER  = (GPIOA->MODER & ~(0xFu << 4)) | (0xAu << 4);

    // PA9 and PA10 to alternate function 7 (USART1)
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~0x00000FF0u) | 0x00000770u;
    GPIOA->PUPDR  = (GPIOA->PUPDR & ~(3u << 20)) | (1u << 20);   // PA10 pull-up
    GPIOA->MODER  = (GPIOA->MODER & ~(0xFu << 18)) | (0xAu << 18);

    for (int i = 0; i < UART_COUNT; i++) {
        uarts[i]->BRR = (16000000 + 115200 / 2) / 115200;       // rounded
        uarts[i]->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
    }
}

void uart_send(int port, const uint8_t *data, uint32_t len)
{
    USART_TypeDef *uart = uarts[port];

    for (uint32_t i = 0; i < len; i++) {
        while (!(uart->ISR & USART_ISR_TXE)) { }
        uart->TDR = data[i];
    }
    while (!(uart->ISR & USART_ISR_TC)) { }   // last bit is on the wire
}

int uart_receive(int port, uint8_t *byte)
{
    USART_TypeDef *uart = uarts[port];

    if (uart->ISR & USART_ISR_ORE)
        uart->ICR = USART_ICR_ORECF;  // missed a byte, the CRC will notice
    if (!(uart->ISR & USART_ISR_RXNE))
        return 0;
    *byte = uart->RDR;
    return 1;
}
