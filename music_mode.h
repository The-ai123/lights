#ifndef MUSIC_MODE_H
#define MUSIC_MODE_H

#include <stdbool.h>
#include <stdint.h>
#include "audio_analysis.h"

typedef struct {
    float hue, red_level, speed_level;
    float bass_baseline, previous_bass;
    uint32_t last_audio_ms, quiet_since_ms, last_bass_ms;
    bool resting, quiet_pending, have_audio, have_bass_hit, pulse_pending;
} music_mode_t;

void music_mode_reset(music_mode_t *mode);
void music_mode_audio(music_mode_t *mode, const audio_features_t *features, uint32_t now_ms);
void music_mode_update(music_mode_t *mode, float dt_seconds, uint32_t now_ms);

#endif
