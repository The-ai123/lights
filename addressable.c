#include "addressable.h"
#include "addressable.pio.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"

// The joined TX FIFO holds the entire eight-pixel frame. No busy wait, DMA
// channel, or interrupt masking is needed for this short strip.
_Static_assert(ADDRESSABLE_LED_COUNT <= 8, "Longer strips need a buffered/DMA driver");
static PIO strip_pio = pio0;
static int strip_sm;
static uint32_t next_frame_us;

void addressable_init(void)
{
    strip_sm = pio_claim_unused_sm(strip_pio, true);
    uint offset = pio_add_program(strip_pio, &addressable_program);
    pio_gpio_init(strip_pio, ADDRESSABLE_PIN);
    pio_sm_set_consecutive_pindirs(strip_pio, strip_sm, ADDRESSABLE_PIN, 1, true);
    pio_sm_config config = addressable_program_get_default_config(offset);
    sm_config_set_sideset_pins(&config, ADDRESSABLE_PIN);
    sm_config_set_out_shift(&config, false, true, ADDRESSABLE_RGBW ? 32 : 24);
    sm_config_set_fifo_join(&config, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&config, (float)clock_get_hz(clk_sys) /
        (800000.0f * (addressable_T1 + addressable_T2 + addressable_T3)));
    pio_sm_init(strip_pio, strip_sm, offset, &config);
    pio_sm_set_enabled(strip_pio, strip_sm, true);
    next_frame_us = time_us_32() + 300u;
}

bool addressable_try_show(const bar_pixel_t pixels[ADDRESSABLE_LED_COUNT])
{
    uint32_t now_us = time_us_32();
    if ((int32_t)(now_us - next_frame_us) < 0 ||
        !pio_sm_is_tx_fifo_empty(strip_pio, strip_sm)) return false;
    // Preload while stopped at the low-level FIFO stall. An interrupt during
    // these writes cannot introduce a gap in the middle of the LED frame.
    pio_sm_set_enabled(strip_pio, strip_sm, false);
    for (unsigned i = 0; i < ADDRESSABLE_LED_COUNT; ++i) {
        uint8_t first = ADDRESSABLE_GRB ? pixels[i].g : pixels[i].r;
        uint8_t second = ADDRESSABLE_GRB ? pixels[i].r : pixels[i].g;
        uint32_t word = ((uint32_t)first << 24) | ((uint32_t)second << 16) |
                        ((uint32_t)pixels[i].b << 8);
        // MSB first; 24-bit RGB ignores the low byte, RGBW sends it as zero white.
        pio_sm_put(strip_pio, strip_sm, word);
    }
    pio_sm_set_enabled(strip_pio, strip_sm, true);
    // Allow transmission plus a conservative 300 us low reset before next frame.
    next_frame_us = time_us_32() + ADDRESSABLE_LED_COUNT * (ADDRESSABLE_RGBW ? 40u : 30u) + 300u;
    return true;
}
