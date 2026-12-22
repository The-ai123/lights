#include "lcd1602_protocol.h"
#include "config.h"

void lcd1602_encode_nibble(uint8_t high_nibble, bool data, uint8_t out[3])
{
    uint8_t value = (high_nibble & 0xf0u) | LCD_BACKLIGHT_MASK | (data ? LCD_RS_MASK : 0);
    out[0] = value;
    out[1] = value | LCD_ENABLE_MASK;
    out[2] = value;
}

void lcd1602_encode_byte(uint8_t value, bool data, uint8_t out[6])
{
    lcd1602_encode_nibble(value, data, out);
    lcd1602_encode_nibble((uint8_t)(value << 4), data, out + 3);
}
