/**
 * stm32f103_regs.h - minimal bare-metal register definitions for the
 * STM32F103 (Cortex-M3). Written from the STM32F103 reference manual
 * (RM0008); only the peripherals this project uses are defined.
 *
 * Author: Mariusz Swistak | License: MIT
 */
#ifndef STM32F103_REGS_H
#define STM32F103_REGS_H

#include <stdint.h>

#define __IO volatile

/* ---------------- Memory map ---------------- */
#define FLASH_R_BASE   0x40022000UL
#define RCC_BASE       0x40021000UL
#define GPIOA_BASE     0x40010800UL
#define GPIOB_BASE     0x40010C00UL
#define GPIOC_BASE     0x40011000UL
#define AFIO_BASE      0x40010000UL
#define EXTI_BASE      0x40010400UL
#define USART1_BASE    0x40013800UL
#define I2C1_BASE      0x40005400UL
#define NVIC_BASE      0xE000E100UL
#define SYSTICK_BASE   0xE000E010UL
#define SCB_BASE       0xE000ED00UL

/* ---------------- Peripheral structs ---------------- */
typedef struct {
    __IO uint32_t CR, CFGR, CIR, APB2RSTR, APB1RSTR, AHBENR,
                  APB2ENR, APB1ENR, BDCR, CSR;
} RCC_TypeDef;

typedef struct {
    __IO uint32_t CRL, CRH, IDR, ODR, BSRR, BRR, LCKR;
} GPIO_TypeDef;

typedef struct {
    __IO uint32_t EVCR, MAPR, EXTICR[4], MAPR2;
} AFIO_TypeDef;

typedef struct {
    __IO uint32_t IMR, EMR, RTSR, FTSR, SWIER, PR;
} EXTI_TypeDef;

typedef struct {
    __IO uint32_t SR, DR, BRR, CR1, CR2, CR3, GTPR;
} USART_TypeDef;

typedef struct {
    __IO uint32_t CR1, CR2, OAR1, OAR2, DR, SR1, SR2, CCR, TRISE;
} I2C_TypeDef;

typedef struct {
    __IO uint32_t ACR, KEYR, OPTKEYR, SR, CR, AR, RESERVED, OBR, WRPR;
} FLASH_TypeDef;

typedef struct {
    __IO uint32_t ISER[8];
         uint32_t RES0[24];
    __IO uint32_t ICER[8];
         uint32_t RES1[24];
    __IO uint32_t ISPR[8];
         uint32_t RES2[24];
    __IO uint32_t ICPR[8];
} NVIC_TypeDef;

typedef struct {
    __IO uint32_t CTRL, LOAD, VAL, CALIB;
} SysTick_TypeDef;

#define RCC     ((RCC_TypeDef *)     RCC_BASE)
#define GPIOA   ((GPIO_TypeDef *)    GPIOA_BASE)
#define GPIOB   ((GPIO_TypeDef *)    GPIOB_BASE)
#define GPIOC   ((GPIO_TypeDef *)    GPIOC_BASE)
#define AFIO    ((AFIO_TypeDef *)    AFIO_BASE)
#define EXTI    ((EXTI_TypeDef *)    EXTI_BASE)
#define USART1  ((USART_TypeDef *)   USART1_BASE)
#define I2C1    ((I2C_TypeDef *)     I2C1_BASE)
#define FLASH_R ((FLASH_TypeDef *)   FLASH_R_BASE)
#define NVIC    ((NVIC_TypeDef *)    NVIC_BASE)
#define SYSTICK ((SysTick_TypeDef *) SYSTICK_BASE)

/* ---------------- Bit definitions (only what we use) ---------------- */
/* RCC_CR */
#define RCC_CR_HSEON        (1UL << 16)
#define RCC_CR_HSERDY       (1UL << 17)
#define RCC_CR_PLLON        (1UL << 24)
#define RCC_CR_PLLRDY       (1UL << 25)
/* RCC_CFGR */
#define RCC_CFGR_SW_PLL     (2UL << 0)
#define RCC_CFGR_SWS_PLL    (2UL << 2)
#define RCC_CFGR_PPRE1_DIV2 (4UL << 8)
#define RCC_CFGR_PLLSRC_HSE (1UL << 16)
#define RCC_CFGR_PLLMUL9    (7UL << 18)
/* RCC_APB2ENR */
#define RCC_APB2ENR_AFIOEN   (1UL << 0)
#define RCC_APB2ENR_IOPAEN   (1UL << 2)
#define RCC_APB2ENR_IOPBEN   (1UL << 3)
#define RCC_APB2ENR_IOPCEN   (1UL << 4)
#define RCC_APB2ENR_USART1EN (1UL << 14)
/* RCC_APB1ENR */
#define RCC_APB1ENR_I2C1EN   (1UL << 21)
/* USART */
#define USART_SR_TXE    (1UL << 7)
#define USART_SR_TC     (1UL << 6)
#define USART_CR1_UE    (1UL << 13)
#define USART_CR1_TE    (1UL << 3)
/* I2C SR1 */
#define I2C_SR1_SB      (1UL << 0)
#define I2C_SR1_ADDR    (1UL << 1)
#define I2C_SR1_BTF     (1UL << 2)
#define I2C_SR1_RXNE    (1UL << 6)
#define I2C_SR1_TXE     (1UL << 7)
#define I2C_SR1_BERR    (1UL << 8)
#define I2C_SR1_ARLO    (1UL << 9)
#define I2C_SR1_AF      (1UL << 10)
/* I2C SR2 */
#define I2C_SR2_BUSY    (1UL << 1)
/* I2C CR1 */
#define I2C_CR1_PE      (1UL << 0)
#define I2C_CR1_START   (1UL << 8)
#define I2C_CR1_STOP    (1UL << 9)
#define I2C_CR1_ACK     (1UL << 10)
#define I2C_CR1_SWRST   (1UL << 15)
/* SysTick */
#define SYSTICK_CTRL_ENABLE    (1UL << 0)
#define SYSTICK_CTRL_TICKINT   (1UL << 1)
#define SYSTICK_CTRL_CLKSOURCE (1UL << 2)
/* IRQ numbers */
#define IRQ_EXTI1       7

static inline void nvic_enable_irq(int irq)
{
    NVIC->ISER[irq >> 5] = 1UL << (irq & 31);
}

#endif /* STM32F103_REGS_H */
