#ifndef MUSIC_MODE_H
#define MUSIC_MODE_H

#include <stdbool.h>
#include <stdint.h>
#include "audio_analysis.h"
#include "config.h"

typedef struct {
    float baseline, deviation, previous, interval_ms;
    uint32_t last_onset_ms;
    unsigned consistent_hits;
    bool have_onset;
} beat_band_t;

typedef struct {
    float hue, red_level, speed_level;
    beat_band_t beat[AUDIO_BEAT_BANDS];
    int selected_beat_band;
    uint32_t audio_started_ms;
    uint32_t beat_search_step_ms;
    unsigned beat_band_limit; // 3..7 bands: caps 250, 500, 2000, 4000, 8000 Hz.
    bool beat_fallback;
    float rest_power[REST_AVERAGE_FRAMES], rest_power_sum, rest_average;
    unsigned rest_index, rest_count;
    float rms_baseline, previous_rms, rest_resume_rms;
    float song_power, song_rms, brightness, brightness_target;
    uint32_t quieter_since_ms;
    bool have_song_reference, quieter_pending;
    uint32_t last_audio_ms, quiet_since_ms, last_bass_ms, rest_started_ms;
    bool resting, quiet_pending, have_audio, have_bass_hit, pulse_pending;
    bool timed_rest, quiet_suppressed;
    bool blue_mode;
    bool additive_bass;
} music_mode_t;

void music_mode_reset(music_mode_t *mode);
void music_mode_reset_blue(music_mode_t *mode);
void music_mode_reset_additive(music_mode_t *mode);
void music_mode_audio(music_mode_t *mode, const audio_features_t *features, uint32_t now_ms);
void music_mode_update(music_mode_t *mode, float dt_seconds, uint32_t now_ms);

#endif
