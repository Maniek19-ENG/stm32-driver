/**
 * uart.c - minimal USART1 TX-only logging (PA9, 115200 8N1).
 * No libc dependency: tiny decimal/signed formatting helpers included.
 */
#include "stm32f103_regs.h"
#include "system.h"
#include "uart.h"

void uart_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_USART1EN;

    /* PA9: alternate function push-pull, 50 MHz. */
    GPIOA->CRH &= ~(0xFUL << 4);
    GPIOA->CRH |=  (0xBUL << 4);

    /* 72 MHz / 115200 = 625 -> BRR = 0x271 (mantissa 39, fraction 1). */
    USART1->BRR = SYSCLK_HZ / 115200U;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE;
}

void uart_putc(char c)
{
    while (!(USART1->SR & USART_SR_TXE)) { }
    USART1->DR = (uint32_t)c;
}

void uart_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') uart_putc('\r');
        uart_putc(*s++);
    }
}

void uart_put_int(int32_t v)
{
    char buf[12];
    int  i = 0;
    uint32_t u;

    if (v < 0) { uart_putc('-'); u = (uint32_t)(-v); }
    else       { u = (uint32_t)v; }

    do { buf[i++] = (char)('0' + (u % 10)); u /= 10; } while (u);
    while (i--) uart_putc(buf[i]);
}

/** Print a milli-unit value as a decimal, e.g. 1234 -> "1.234". */
void uart_put_milli(int32_t mv)
{
    if (mv < 0) { uart_putc('-'); mv = -mv; }
    uart_put_int(mv / 1000);
    uart_putc('.');
    int32_t frac = mv % 1000;
    uart_putc((char)('0' + frac / 100));
    uart_putc((char)('0' + (frac / 10) % 10));
    uart_putc((char)('0' + frac % 10));
}
