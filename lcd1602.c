#include "lcd1602.h"
#include "lcd1602_protocol.h"
#include "display_status.h"
#include "config.h"
#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include <string.h>

_Static_assert(DISPLAY_SDA_PIN % 4 == 0 && DISPLAY_SCL_PIN == DISPLAY_SDA_PIN + 1,
               "Display requires a valid I2C0 SDA/SCL pair");
_Static_assert(LCD_I2C_HZ <= 100000u, "PCF8574 requires standard-mode I2C");
_Static_assert(LCD_I2C_ADDRESS <= 0x7f, "Use a 7-bit LCD address");

typedef enum { PROBE, WAKE_1, WAKE_2, WAKE_3, SET_4_BIT,
               FUNCTION_SET, DISPLAY_OFF, CLEAR, ENTRY_MODE, DISPLAY_ON, READY } lcd_stage_t;
static lcd_stage_t stage;
static char wanted[STATUS_ROWS][STATUS_COLUMNS + 1];
static char sent[STATUS_ROWS][STATUS_COLUMNS];
static uint8_t address, probe_index;
static uint32_t next_action_us;
static uint32_t next_health_us;
static bool check_before_update;
static int cursor_address = -1;

void lcd1602_init(void)
{
    if (!LCD_ENABLED) return;
    i2c_init(i2c0, LCD_I2C_HZ);
    gpio_set_function(DISPLAY_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(DISPLAY_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(DISPLAY_SDA_PIN);
    gpio_pull_up(DISPLAY_SCL_PIN);
    memset(wanted, ' ', sizeof(wanted));
    for (unsigned row = 0; row < STATUS_ROWS; ++row) wanted[row][STATUS_COLUMNS] = '\0';
    memset(sent, 0, sizeof(sent));
    stage = PROBE;
    probe_index = address = 0;
    check_before_update = true;
    next_action_us = time_us_32() + 50000u;
}

void lcd1602_set_status(unsigned mode, const char *flavor, bool swapped)
{
    display_status_format(mode, flavor, swapped, wanted);
    check_before_update = true;
}

void lcd1602_set_adc(uint16_t reading)
{
    display_status_format_adc(reading, wanted);
    check_before_update = true;
}

static void restart_probe(void)
{
    // An absent/disconnected LCD cannot indefinitely block the lighting loop.
    stage = PROBE;
    address = probe_index = 0;
    cursor_address = -1;
    memset(sent, 0, sizeof(sent));
    next_action_us = time_us_32() + LCD_RETRY_MS * 1000u;
}

static bool write_port(const uint8_t *values, unsigned count)
{
    if (i2c_write_timeout_us(i2c0, address, values, count, false, LCD_I2C_TIMEOUT_US) == (int)count)
        return true;
    restart_probe();
    return false;
}

static bool send_byte(uint8_t value, bool data)
{
    uint8_t port_values[6];
    lcd1602_encode_byte(value, data, port_values);
    return write_port(port_values, sizeof(port_values));
}

void lcd1602_service(void)
{
    if (!LCD_ENABLED) return;
    uint32_t now_us = time_us_32();
    if ((int32_t)(now_us - next_action_us) < 0) return;
    if (stage == PROBE) {
        static const uint8_t common[] = {0x27, 0x3f};
        uint8_t candidate = LCD_I2C_ADDRESS ? LCD_I2C_ADDRESS : common[probe_index];
        uint8_t backlight = LCD_BACKLIGHT_MASK; // Enable stays low; safe port-only probe.
        int result = i2c_write_timeout_us(i2c0, candidate, &backlight, 1, false, LCD_I2C_TIMEOUT_US);
        if (result == 1) {
            address = candidate;
            stage = WAKE_1;
            next_action_us = time_us_32() + 50000u;
        } else {
            probe_index = LCD_I2C_ADDRESS ? 0 : (probe_index + 1) % 2;
            next_action_us = time_us_32() + (probe_index == 0 ? LCD_RETRY_MS * 1000u : 1000u);
        }
        return;
    }

    if (stage >= WAKE_1 && stage <= SET_4_BIT) {
        uint8_t port_values[3];
        lcd1602_encode_nibble(stage == SET_4_BIT ? 0x20 : 0x30, false, port_values);
        lcd_stage_t next = (lcd_stage_t)(stage + 1);
        uint32_t delay = stage == WAKE_1 ? 5000u : 200u;
        if (write_port(port_values, sizeof(port_values))) {
            stage = next;
            next_action_us = time_us_32() + delay;
        }
        return;
    }

    if (stage != READY) {
        uint8_t command = 0;
        switch (stage) {
            case FUNCTION_SET:
                command = 0x20; // User verified one-line drive gives clear text.
                break;
            case DISPLAY_OFF: command = 0x08; break;
            case CLEAR: command = 0x01; break;
            case ENTRY_MODE: command = 0x06; break;
            case DISPLAY_ON: command = 0x0c; break; // No cursor/blink.
            default: return;
        }
        lcd_stage_t next = (lcd_stage_t)(stage + 1);
        uint32_t delay = stage == CLEAR ? 2000u : 100u;
        if (send_byte(command, false)) {
            stage = next;
            next_action_us = time_us_32() + delay;
            if (stage == READY) {
                memset(sent, 0, sizeof(sent));
                cursor_address = 0;
                next_health_us = time_us_32() + LCD_HEALTH_CHECK_MS * 1000u;
                check_before_update = false;
            }
        }
        return;
    }

    // PCF8574 outputs reset high at power-on. Every completed write leaves E
    // low, so E reading high indicates a reset, even if unplug/replug happened
    // between checks. Read before a mode update so a write cannot hide reset.
    // This reads the expander port, not LCD data: no enable pulses are generated.
    if (check_before_update || (int32_t)(now_us - next_health_us) >= 0) {
        uint8_t port;
        int result = i2c_read_timeout_us(i2c0, address, &port, 1, false, LCD_I2C_TIMEOUT_US);
        check_before_update = false;
        if (result != 1) {
            restart_probe();
        } else if (port & LCD_ENABLE_MASK) {
            restart_probe();
            next_action_us = time_us_32();
        } else {
            next_health_us = time_us_32() + LCD_HEALTH_CHECK_MS * 1000u;
        }
        return;
    }

    // At most one bounded I2C transaction per service. Only changed characters
    // are written; idle operation performs only the periodic health read.
    unsigned rows = 1; // One-line drive uses only its first DDRAM line.
    for (unsigned row = 0; row < rows; ++row) {
        for (unsigned column = 0; column < STATUS_COLUMNS; ++column) {
            if (wanted[row][column] == sent[row][column]) continue;
            int location = (row ? 0x40 : 0) + column;
            if (cursor_address != location) {
                if (send_byte((uint8_t)(0x80u | location), false)) {
                    cursor_address = location;
                    next_action_us = time_us_32() + 100u;
                }
            } else {
                char value = wanted[row][column];
                if (send_byte((uint8_t)value, true)) {
                    sent[row][column] = value;
                    ++cursor_address;
                    next_action_us = time_us_32() + 100u;
                }
            }
            return;
        }
    }
    next_action_us = time_us_32() + 1000u;
}

bool lcd1602_ready(void)
{
    return LCD_ENABLED && stage == READY;
}

uint8_t lcd1602_address(void)
{
    return address;
}
