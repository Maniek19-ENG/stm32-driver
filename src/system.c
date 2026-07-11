/**
 * system.c - clock tree and SysTick setup for the STM32F103 (Blue Pill).
 * HSE 8 MHz crystal * PLL x9 = 72 MHz SYSCLK, APB1 = 36 MHz, APB2 = 72 MHz.
 */
#include "stm32f103_regs.h"
#include "system.h"

static volatile uint32_t s_ticks_ms;

void system_clock_init(void)
{
    /* Two flash wait states are required at 72 MHz (RM0008 3.3.3). */
    FLASH_R->ACR = (FLASH_R->ACR & ~0x7UL) | 0x2UL | (1UL << 4); /* +prefetch */

    /* Start the external 8 MHz crystal. */
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY)) { }

    /* PLL = HSE x 9 = 72 MHz, APB1 = /2 (max 36 MHz). */
    RCC->CFGR = RCC_CFGR_PLLSRC_HSE | RCC_CFGR_PLLMUL9 | RCC_CFGR_PPRE1_DIV2;
    RCC->CR  |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) { }

    /* Switch SYSCLK to the PLL and wait for the switch to take effect. */
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & (3UL << 2)) != RCC_CFGR_SWS_PLL) { }
}

void systick_init(void)
{
    SYSTICK->LOAD = (SYSCLK_HZ / 1000U) - 1U;   /* 1 ms tick */
    SYSTICK->VAL  = 0;
    SYSTICK->CTRL = SYSTICK_CTRL_CLKSOURCE | SYSTICK_CTRL_TICKINT |
                    SYSTICK_CTRL_ENABLE;
}

void SysTick_Handler(void)
{
    s_ticks_ms++;
}

uint32_t millis(void)
{
    return s_ticks_ms;
}

void delay_ms(uint32_t ms)
{
    uint32_t start = s_ticks_ms;
    while ((s_ticks_ms - start) < ms) {
        __asm volatile ("wfi");     /* sleep until the next interrupt */
    }
}
