/**
 * STM32 Real-Time Sensor Driver - demo application
 * ------------------------------------------------
 * Target: STM32F103C8 ("Blue Pill") @ 72 MHz
 * Sensor: MPU-6050 IMU on I2C1 (PB6 = SCL, PB7 = SDA), INT -> PA1
 * Output: USART1 TX (PA9) @ 115200, one line per sample at 100 Hz
 *
 * Wiring:
 *   MPU-6050 VCC -> 3V3, GND -> GND, SCL -> PB6, SDA -> PB7, INT -> PA1
 *   (most breakout boards already have I2C pull-ups; otherwise 4.7 kOhm)
 *
 * Author: Mariusz Swistak | License: MIT
 */
#include "stm32f103_regs.h"
#include "system.h"
#include "uart.h"
#include "i2c.h"
#include "mpu6050.h"

static void print_sample(const mpu_sample_t *s)
{
    uart_puts("t=");       uart_put_int((int32_t)s->timestamp_ms);
    uart_puts("ms ax=");   uart_put_milli(mpu6050_accel_mg(s->accel[0]));
    uart_puts("g ay=");    uart_put_milli(mpu6050_accel_mg(s->accel[1]));
    uart_puts("g az=");    uart_put_milli(mpu6050_accel_mg(s->accel[2]));
    uart_puts("g gx=");    uart_put_int(mpu6050_gyro_mdps(s->gyro[0]) / 1000);
    uart_puts("dps gy=");  uart_put_int(mpu6050_gyro_mdps(s->gyro[1]) / 1000);
    uart_puts("dps gz=");  uart_put_int(mpu6050_gyro_mdps(s->gyro[2]) / 1000);
    uart_puts("dps T=");   uart_put_milli(mpu6050_temp_mdegc(s->temp_raw));
    uart_puts("C\n");
}

int main(void)
{
    system_clock_init();
    systick_init();
    uart_init();
    i2c_init();

    uart_puts("\n=== STM32F103 + MPU-6050 real-time driver ===\n");

    mpu_status_t st = mpu6050_init();
    if (st != MPU_OK) {
        uart_puts("MPU-6050 init failed (");
        uart_put_int((int32_t)st);
        uart_puts(") - check wiring, halting.\n");
        for (;;) { __asm volatile ("wfi"); }
    }
    uart_puts("MPU-6050 online, streaming at 100 Hz...\n");

    uint32_t last_report = millis();
    uint32_t samples = 0;

    for (;;) {
        mpu_sample_t s;
        if (mpu6050_poll(&s) == MPU_OK) {
            samples++;
            print_sample(&s);
        } else {
            __asm volatile ("wfi");   /* sleep until the next interrupt */
        }

        /* Once a second, sanity-check the interrupt rate (~100 Hz). */
        if (millis() - last_report >= 1000) {
            uart_puts("# rate=");
            uart_put_int((int32_t)samples);
            uart_puts(" Hz irq_total=");
            uart_put_int((int32_t)mpu6050_irq_count());
            uart_puts("\n");
            samples = 0;
            last_report = millis();
        }
    }
}
