#ifndef TEST_I2C_H
#define TEST_I2C_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define i2c0 ((void *)0)
void i2c_init(void *bus, unsigned hz);
int i2c_write_timeout_us(void *bus, uint8_t address, const uint8_t *data,
                         size_t count, bool nostop, unsigned timeout);
int i2c_read_timeout_us(void *bus, uint8_t address, uint8_t *data,
                        size_t count, bool nostop, unsigned timeout);
#endif
