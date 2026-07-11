/**
 * mpu6050.c - interrupt-driven driver for the InvenSense MPU-6050
 * 6-axis IMU (3-axis accelerometer + 3-axis gyroscope) over I2C.
 *
 * Acquisition model:
 *   - The sensor is configured for a 100 Hz sample rate and asserts its
 *     INT pin when a new sample is ready.
 *   - INT is wired to PA1; EXTI1 fires on the rising edge and sets a flag.
 *   - The main loop (or RTOS task) calls mpu6050_poll(), which performs
 *     the 14-byte burst read *outside* interrupt context. Keeping the I2C
 *     transaction out of the ISR keeps interrupt latency deterministic.
 */
#include "stm32f103_regs.h"
#include "system.h"
#include "i2c.h"
#include "mpu6050.h"

/* ---- register map (datasheet RM-MPU-6000A) ---- */
#define REG_SMPLRT_DIV   0x19
#define REG_CONFIG       0x1A
#define REG_GYRO_CONFIG  0x1B
#define REG_ACCEL_CONFIG 0x1C
#define REG_INT_PIN_CFG  0x37
#define REG_INT_ENABLE   0x38
#define REG_INT_STATUS   0x3A
#define REG_ACCEL_XOUT_H 0x3B
#define REG_PWR_MGMT_1   0x6B
#define REG_WHO_AM_I     0x75

#define WHO_AM_I_VALUE   0x68

static volatile uint32_t s_data_ready;   /* set by EXTI1, cleared by poll */
static volatile uint32_t s_irq_count;    /* diagnostics                   */

/* ------------------------------------------------------------------ */

/** EXTI1 ISR - INT pin of the MPU-6050 (PA1, rising edge). */
void EXTI1_IRQHandler(void)
{
    if (EXTI->PR & (1UL << 1)) {
        EXTI->PR = 1UL << 1;          /* write 1 to clear */
        s_data_ready = 1;
        s_irq_count++;
    }
}

static void exti_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_AFIOEN;

    /* PA1: floating input (the MPU-6050 push-pull drives it). */
    GPIOA->CRL &= ~(0xFUL << 4);
    GPIOA->CRL |=  (0x4UL << 4);

    AFIO->EXTICR[0] &= ~(0xFUL << 4);     /* EXTI1 <- port A */
    EXTI->RTSR |= 1UL << 1;               /* rising edge     */
    EXTI->IMR  |= 1UL << 1;               /* unmask          */
    nvic_enable_irq(IRQ_EXTI1);
}

/* ------------------------------------------------------------------ */

mpu_status_t mpu6050_init(void)
{
    uint8_t who = 0;

    /* Identify the chip before touching anything else. */
    if (i2c_read_regs(MPU6050_ADDR, REG_WHO_AM_I, &who, 1) != I2C_OK)
        return MPU_ERR_BUS;
    if (who != WHO_AM_I_VALUE)
        return MPU_ERR_ID;

    /* Wake up (device boots in sleep mode), clock from gyro X PLL. */
    if (i2c_write_reg(MPU6050_ADDR, REG_PWR_MGMT_1, 0x01) != I2C_OK)
        return MPU_ERR_BUS;
    delay_ms(50);

    /* DLPF 44 Hz -> internal rate 1 kHz; SMPLRT_DIV 9 -> 100 Hz output. */
    i2c_write_reg(MPU6050_ADDR, REG_CONFIG,       0x03);
    i2c_write_reg(MPU6050_ADDR, REG_SMPLRT_DIV,   9);
    i2c_write_reg(MPU6050_ADDR, REG_GYRO_CONFIG,  0x08);  /* +/- 500 dps */
    i2c_write_reg(MPU6050_ADDR, REG_ACCEL_CONFIG, 0x00);  /* +/- 2 g     */

    /* INT: active high, push-pull, 50 us pulse; data-ready source only. */
    i2c_write_reg(MPU6050_ADDR, REG_INT_PIN_CFG, 0x00);
    i2c_write_reg(MPU6050_ADDR, REG_INT_ENABLE,  0x01);

    exti_init();
    return MPU_OK;
}

bool mpu6050_data_ready(void)
{
    return s_data_ready != 0;
}

uint32_t mpu6050_irq_count(void)
{
    return s_irq_count;
}

mpu_status_t mpu6050_poll(mpu_sample_t *out)
{
    if (!s_data_ready)
        return MPU_NO_DATA;
    s_data_ready = 0;

    /* Burst-read all 14 data registers in one transaction so the sample
       is guaranteed to be coherent (the MPU latches them together). */
    uint8_t raw[14];
    if (i2c_read_regs(MPU6050_ADDR, REG_ACCEL_XOUT_H, raw, 14) != I2C_OK)
        return MPU_ERR_BUS;

    out->accel[0] = (int16_t)((raw[0]  << 8) | raw[1]);
    out->accel[1] = (int16_t)((raw[2]  << 8) | raw[3]);
    out->accel[2] = (int16_t)((raw[4]  << 8) | raw[5]);
    out->temp_raw = (int16_t)((raw[6]  << 8) | raw[7]);
    out->gyro[0]  = (int16_t)((raw[8]  << 8) | raw[9]);
    out->gyro[1]  = (int16_t)((raw[10] << 8) | raw[11]);
    out->gyro[2]  = (int16_t)((raw[12] << 8) | raw[13]);
    out->timestamp_ms = millis();
    return MPU_OK;
}

/* Scale helpers - integer math, no floating point needed on the M3. */
int32_t mpu6050_accel_mg(int16_t raw)   /* +/- 2 g  -> 16384 LSB/g  */
{
    return ((int32_t)raw * 1000) / 16384;
}

int32_t mpu6050_gyro_mdps(int16_t raw)  /* +/- 500 dps -> 65.5 LSB/dps */
{
    return ((int32_t)raw * 10000) / 655;
}

int32_t mpu6050_temp_mdegc(int16_t raw) /* T = raw/340 + 36.53 degC  */
{
    return ((int32_t)raw * 1000) / 340 + 36530;
}
