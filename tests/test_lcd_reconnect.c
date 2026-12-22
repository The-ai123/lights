#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lcd1602.h"
#include "config.h"
#include "hardware/i2c.h"

static uint32_t clock_us;
static bool connected = true;
static uint8_t port = 0xff;
static unsigned transactions, writes, reads, resets;
static unsigned captured_count;
static char captured[128];
static unsigned one_line_commands, two_line_commands;

uint32_t time_us_32(void) { return clock_us; }
void gpio_set_function(unsigned pin, unsigned function) { (void)pin; (void)function; }
void gpio_pull_up(unsigned pin) { (void)pin; }
void i2c_init(void *bus, unsigned hz) { (void)bus; (void)hz; }

int i2c_write_timeout_us(void *bus, uint8_t address, const uint8_t *data,
                         size_t count, bool nostop, unsigned timeout)
{
    (void)bus; (void)nostop; (void)timeout;
    ++transactions;
    ++writes;
    if (!connected || address != 0x27) return -1;
    port = data[count - 1];
    if (count == 3 && (data[0] & 0xf0) == 0x30) ++resets;
    if (count == 6 && (data[0] & LCD_RS_MASK) && captured_count < sizeof(captured))
        captured[captured_count++] = (char)((data[0] & 0xf0) | (data[3] >> 4));
    if (count == 6 && !(data[0] & LCD_RS_MASK)) {
        unsigned command = (data[0] & 0xf0) | (data[3] >> 4);
        if (command == 0x20) ++one_line_commands;
        if (command == 0x28) ++two_line_commands;
    }
    return (int)count;
}

int i2c_read_timeout_us(void *bus, uint8_t address, uint8_t *data,
                        size_t count, bool nostop, unsigned timeout)
{
    (void)bus; (void)count; (void)nostop; (void)timeout;
    ++transactions;
    ++reads;
    if (!connected || address != 0x27) return -1;
    *data = port;
    return 1;
}

static void run_ms(unsigned milliseconds)
{
    for (unsigned i = 0; i < milliseconds; ++i) {
        unsigned before = transactions;
        lcd1602_service();
        assert(transactions - before <= 1);
        clock_us += 1000;
    }
}

static void assert_redrawn(const char *mode)
{
    assert(lcd1602_ready());
    assert(captured_count == 16);
    assert(memcmp(captured, mode, strlen(mode)) == 0);
}

int main(void)
{
    lcd1602_init();
    lcd1602_set_status(1, "", false);
    run_ms(300);
    assert_redrawn("MODE 1");
    unsigned prior_writes = writes;
    run_ms(1000);
    assert(writes == prior_writes); // Health reads do not flicker/rewrite text.
    assert(reads >= 2);

    // Entire unplug/replug between service calls, with no text change.
    port = 0xff;
    captured_count = 0;
    unsigned prior_resets = resets;
    run_ms(800);
    assert_redrawn("MODE 1");
    assert(resets == prior_resets + 3);

    // Mode change immediately after reconnect must check before writing text.
    port = 0xff;
    captured_count = 0;
    lcd1602_set_status(3, "", false);
    prior_writes = writes;
    run_ms(1);
    assert(writes == prior_writes);
    run_ms(300);
    assert_redrawn("MODE 3");

    connected = false;
    run_ms(600);
    assert(!lcd1602_ready());
    lcd1602_set_status(2, "SOLID BLUE", false);
    connected = true;
    port = 0xff;
    captured_count = 0;
    run_ms(LCD_RETRY_MS + 300);
    assert_redrawn("M2 SOLID BLUE");

    // Health deadline and service scheduling survive the 32-bit timer wrap.
    clock_us = UINT32_MAX - 150000u;
    lcd1602_init();
    lcd1602_set_status(1, "", false);
    captured_count = 0;
    run_ms(800);
    assert_redrawn("MODE 1");
    assert(one_line_commands > 0 && two_line_commands == 0);
    captured_count = 0;
    lcd1602_set_adc(4095);
    run_ms(100);
    assert(memcmp(captured, "26:4095", 7) == 0);
    port = 0xff;
    captured_count = 0;
    lcd1602_set_adc(1234);
    run_ms(300);
    assert_redrawn("26:1234"); // Reconnect restores latest live ADC value.
    captured_count = 0;
    lcd1602_set_status(1, "", false);
    run_ms(100);
    assert(memcmp(captured, "MODE 1", 6) == 0);
    puts("LCD reconnect tests passed");
    return 0;
}
