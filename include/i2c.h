#ifndef I2C_H
#define I2C_H
#include <stdint.h>

typedef enum {
    I2C_OK = 0,
    I2C_ERR_TIMEOUT,
    I2C_ERR_NACK,
    I2C_ERR_BUSY,
} i2c_status_t;

void         i2c_init(void);
void         i2c_bus_recover(void);
i2c_status_t i2c_write(uint8_t addr, const uint8_t *data, uint32_t len);
i2c_status_t i2c_read(uint8_t addr, uint8_t *data, uint32_t len);
i2c_status_t i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t val);
i2c_status_t i2c_read_regs(uint8_t addr, uint8_t reg,
                           uint8_t *data, uint32_t len);

#endif
