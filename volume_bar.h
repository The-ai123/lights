#ifndef VOLUME_BAR_H
#define VOLUME_BAR_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"

typedef struct {
    float level;
    uint32_t last_audio_ms;
    bool have_audio;
} volume_bar_t;

typedef struct { uint8_t r, g, b; } bar_pixel_t;

void volume_bar_reset(volume_bar_t *bar);
void volume_bar_audio(volume_bar_t *bar, float rms, uint32_t now_ms);
void volume_bar_render(volume_bar_t *bar, uint32_t now_ms,
                       bar_pixel_t pixels[ADDRESSABLE_LED_COUNT]);

#endif
