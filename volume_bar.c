#include "volume_bar.h"
#include <math.h>
#include <string.h>

_Static_assert(ADDRESSABLE_LED_COUNT > 0, "Volume bar needs LEDs");
_Static_assert(VOLUME_BAR_GREEN_LEDS + VOLUME_BAR_YELLOW_LEDS < ADDRESSABLE_LED_COUNT,
               "Leave at least one red LED");
_Static_assert(VOLUME_BAR_FULL_RMS > VOLUME_BAR_FLOOR_RMS, "Invalid volume meter range");
_Static_assert(VOLUME_BAR_UPDATE_HZ > 0 && VOLUME_BAR_UPDATE_HZ <= 1000,
               "Volume bar update rate must be 1..1000 Hz");

void volume_bar_reset(volume_bar_t *bar)
{
    memset(bar, 0, sizeof(*bar));
}

void volume_bar_audio(volume_bar_t *bar, float rms, uint32_t now_ms)
{
    float dt = bar->have_audio ? (float)(uint32_t)(now_ms - bar->last_audio_ms) / 1000.0f :
                                (float)AUDIO_FFT_SIZE / AUDIO_SAMPLE_RATE;
    float target = fminf(1.0f, fmaxf(0.0f,
        (rms - VOLUME_BAR_FLOOR_RMS) / (VOLUME_BAR_FULL_RMS - VOLUME_BAR_FLOOR_RMS)));
    float seconds = target > bar->level ? VOLUME_BAR_ATTACK_SECONDS : VOLUME_BAR_RELEASE_SECONDS;
    if (seconds <= 0.0f) bar->level = target;
    else bar->level += dt / (seconds + dt) * (target - bar->level);
    bar->last_audio_ms = now_ms;
    bar->have_audio = true;
}

void volume_bar_render(volume_bar_t *bar, uint32_t now_ms,
                       bar_pixel_t pixels[ADDRESSABLE_LED_COUNT])
{
    if (!bar->have_audio || (uint32_t)(now_ms - bar->last_audio_ms) >= AUDIO_STALE_MS)
        bar->level = 0.0f;
    for (unsigned i = 0; i < ADDRESSABLE_LED_COUNT; ++i) {
        float fill = fminf(1.0f, fmaxf(0.0f, bar->level * ADDRESSABLE_LED_COUNT - i));
        uint8_t brightness = (uint8_t)lroundf(255.0f * VOLUME_BAR_BRIGHTNESS * fill);
        bar_pixel_t pixel = {0};
        if (i < VOLUME_BAR_GREEN_LEDS) pixel.g = brightness;
        else if (i < VOLUME_BAR_GREEN_LEDS + VOLUME_BAR_YELLOW_LEDS)
            pixel.r = pixel.g = brightness;
        else pixel.r = brightness;
        unsigned index = VOLUME_BAR_REVERSED ? ADDRESSABLE_LED_COUNT - 1 - i : i;
        pixels[index] = pixel;
    }
}
