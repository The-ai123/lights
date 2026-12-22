#ifndef LCD1602_H
#define LCD1602_H
#include <stdbool.h>
#include <stdint.h>

void lcd1602_init(void);
void lcd1602_set_status(unsigned mode, const char *flavor, bool swapped);
void lcd1602_set_adc(uint16_t reading);
void lcd1602_service(void);
bool lcd1602_ready(void);
uint8_t lcd1602_address(void);

#endif
