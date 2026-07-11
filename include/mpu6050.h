#ifndef MPU6050_H
#define MPU6050_H
#include <stdint.h>
#include <stdbool.h>

#define MPU6050_ADDR 0x68   /* AD0 low; 0x69 when AD0 high */

typedef enum {
    MPU_OK = 0,
    MPU_NO_DATA,
    MPU_ERR_BUS,
    MPU_ERR_ID,
} mpu_status_t;

typedef struct {
    int16_t  accel[3];      /* raw X, Y, Z            */
    int16_t  gyro[3];       /* raw X, Y, Z            */
    int16_t  temp_raw;      /* raw die temperature    */
    uint32_t timestamp_ms;  /* millis() at read time  */
} mpu_sample_t;

mpu_status_t mpu6050_init(void);
bool         mpu6050_data_ready(void);
mpu_status_t mpu6050_poll(mpu_sample_t *out);
uint32_t     mpu6050_irq_count(void);

int32_t mpu6050_accel_mg(int16_t raw);    /* milli-g                */
int32_t mpu6050_gyro_mdps(int16_t raw);   /* milli-degrees/s        */
int32_t mpu6050_temp_mdegc(int16_t raw);  /* milli-degrees Celsius  */

#endif
