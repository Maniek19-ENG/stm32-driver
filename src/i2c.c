/**
 * i2c.c - bare-metal I2C1 master driver for the STM32F103.
 *
 * Pins: PB6 = SCL, PB7 = SDA (alternate function open-drain).
 * Mode: 400 kHz fast mode, 7-bit addressing, polling with hard timeouts.
 *
 * Every bus primitive is bounded by a timeout so a wedged slave can never
 * hang the firmware; i2c_bus_recover() clocks the bus free if a slave is
 * holding SDA low (a classic I2C failure mode after an MCU reset).
 *
 * Exercised by tests/emulate.py, including a slave that freezes mid-transfer.
 */
#include "stm32f103_regs.h"
#include "system.h"
#include "i2c.h"

#define I2C_TIMEOUT_MS 5

/* ------------------------------------------------------------------ */

static i2c_status_t wait_flag(volatile uint32_t *reg, uint32_t flag)
{
    uint32_t start = millis();
    while (!(*reg & flag)) {
        if (I2C1->SR1 & (I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO)) {
            I2C1->SR1 &= ~(I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO);
            I2C1->CR1 |= I2C_CR1_STOP;
            return I2C_ERR_NACK;
        }
        if ((millis() - start) > I2C_TIMEOUT_MS)
            return I2C_ERR_TIMEOUT;
    }
    return I2C_OK;
}

/** Clear ADDR by the SR1-then-SR2 read sequence required by the RM. */
static inline void clear_addr(void)
{
    (void)I2C1->SR1;
    (void)I2C1->SR2;
}

/* ------------------------------------------------------------------ */

void i2c_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN;

    /* PB6/PB7: alternate function open-drain, 2 MHz. */
    GPIOB->CRL &= ~((0xFUL << 24) | (0xFUL << 28));
    GPIOB->CRL |=  ((0xEUL << 24) | (0xEUL << 28));

    /* Reset the peripheral to a known state. */
    I2C1->CR1 = I2C_CR1_SWRST;
    I2C1->CR1 = 0;

    /* APB1 = 36 MHz. Fast mode 400 kHz: CCR = 36 MHz / (3 * 400 kHz) = 30. */
    I2C1->CR2   = 36;                 /* peripheral clock in MHz          */
    I2C1->CCR   = (1UL << 15) | 30;   /* F/S = fast mode, duty 2:1        */
    I2C1->TRISE = (300 * 36) / 1000 + 1;  /* 300 ns max rise time (FM)    */
    I2C1->CR1   = I2C_CR1_PE;
}

void i2c_bus_recover(void)
{
    /* Drive SCL manually (GP open-drain) and clock out up to 9 pulses
       until the slave releases SDA, then re-init the peripheral. */
    I2C1->CR1 = 0;
    GPIOB->CRL &= ~(0xFUL << 24);
    GPIOB->CRL |=  (0x6UL << 24);     /* PB6 = GP open-drain 2 MHz */

    for (int i = 0; i < 9 && !(GPIOB->IDR & (1UL << 7)); ++i) {
        GPIOB->BRR  = 1UL << 6;  delay_ms(1);
        GPIOB->BSRR = 1UL << 6;  delay_ms(1);
    }
    i2c_init();
}

i2c_status_t i2c_write(uint8_t addr, const uint8_t *data, uint32_t len)
{
    i2c_status_t st;

    if (I2C1->SR2 & I2C_SR2_BUSY) {
        i2c_bus_recover();
        if (I2C1->SR2 & I2C_SR2_BUSY)
            return I2C_ERR_BUSY;
    }

    I2C1->CR1 |= I2C_CR1_START;
    if ((st = wait_flag(&I2C1->SR1, I2C_SR1_SB)) != I2C_OK) return st;

    I2C1->DR = (uint32_t)(addr << 1);                    /* write */
    if ((st = wait_flag(&I2C1->SR1, I2C_SR1_ADDR)) != I2C_OK) return st;
    clear_addr();

    for (uint32_t i = 0; i < len; ++i) {
        if ((st = wait_flag(&I2C1->SR1, I2C_SR1_TXE)) != I2C_OK) return st;
        I2C1->DR = data[i];
    }
    if ((st = wait_flag(&I2C1->SR1, I2C_SR1_BTF)) != I2C_OK) return st;

    I2C1->CR1 |= I2C_CR1_STOP;
    return I2C_OK;
}

i2c_status_t i2c_read(uint8_t addr, uint8_t *data, uint32_t len)
{
    i2c_status_t st;

    if (len == 0) return I2C_OK;

    I2C1->CR1 |= I2C_CR1_ACK | I2C_CR1_START;
    if ((st = wait_flag(&I2C1->SR1, I2C_SR1_SB)) != I2C_OK) return st;

    I2C1->DR = (uint32_t)(addr << 1) | 1U;               /* read */
    if ((st = wait_flag(&I2C1->SR1, I2C_SR1_ADDR)) != I2C_OK) return st;

    if (len == 1) {
        /* Single byte: NACK before clearing ADDR (RM0008 26.3.3). */
        I2C1->CR1 &= ~I2C_CR1_ACK;
        clear_addr();
        I2C1->CR1 |= I2C_CR1_STOP;
    } else {
        clear_addr();
    }

    for (uint32_t i = 0; i < len; ++i) {
        if (len > 1 && i == len - 1) {
            /* Last byte of a multi-byte read: NACK + STOP first. */
            I2C1->CR1 &= ~I2C_CR1_ACK;
            I2C1->CR1 |= I2C_CR1_STOP;
        }
        if ((st = wait_flag(&I2C1->SR1, I2C_SR1_RXNE)) != I2C_OK) return st;
        data[i] = (uint8_t)I2C1->DR;
    }
    return I2C_OK;
}

i2c_status_t i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    return i2c_write(addr, buf, 2);
}

i2c_status_t i2c_read_regs(uint8_t addr, uint8_t reg,
                           uint8_t *data, uint32_t len)
{
    i2c_status_t st = i2c_write(addr, &reg, 1);
    if (st != I2C_OK) return st;
    return i2c_read(addr, data, len);
}
