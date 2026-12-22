#ifndef TEST_STDLIB_H
#define TEST_STDLIB_H
#include <stdint.h>
#define GPIO_FUNC_I2C 3
uint32_t time_us_32(void);
void gpio_set_function(unsigned pin, unsigned function);
void gpio_pull_up(unsigned pin);
#endif
