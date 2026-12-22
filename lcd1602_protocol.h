#ifndef LCD1602_PROTOCOL_H
#define LCD1602_PROTOCOL_H
#include <stdbool.h>
#include <stdint.h>

void lcd1602_encode_nibble(uint8_t high_nibble, bool data, uint8_t out[3]);
void lcd1602_encode_byte(uint8_t value, bool data, uint8_t out[6]);

#endif
