#ifndef MODE2_FLAVORS_H
#define MODE2_FLAVORS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    FLAVOR_SOLID_BLUE,
    FLAVOR_RAINBOW,
    FLAVOR_ALTERNATE_BASS,
    FLAVOR_PURPLE_FADE,
    FLAVOR_RAINBOW_PULSE,
    FLAVOR_COUNT
} mode2_flavor_t;

typedef struct { float r, g, b; } flavor_rgb_t;
typedef struct {
    mode2_flavor_t selected, visual;
    uint32_t started_ms, visual_started_ms, last_beat_ms, random_state, changes;
    float rainbow_speed;
    bool have_beat, resting, next_strip2;
    bool pulse_active[2];
    uint32_t pulse_ms[2];
    flavor_rgb_t pulse_color[2];
    unsigned previous_color;
    bool fixed_alternating, have_tempo_beat;
    uint32_t tempo_last_ms, purple_phase_ms;
    uint32_t beat_intervals[4], interval_sum;
    unsigned interval_count, interval_index;
    float purple_period_seconds, purple_phase;
} mode2_flavors_t;

void mode2_flavors_reset(mode2_flavors_t *state, uint32_t now_ms, uint32_t seed);
void mode2_flavors_reset_alternating(mode2_flavors_t *state, uint32_t now_ms);
void mode2_flavors_select(mode2_flavors_t *state, mode2_flavor_t flavor, uint32_t now_ms);
void mode2_flavors_change(mode2_flavors_t *state, uint32_t now_ms);
void mode2_flavors_beat(mode2_flavors_t *state, uint32_t now_ms);
void mode2_flavors_update(mode2_flavors_t *state, uint32_t now_ms, bool audio_fresh);
uint32_t mode2_flavors_pause_ms(const mode2_flavors_t *state, uint32_t now_ms);
const char *mode2_flavor_name(mode2_flavor_t flavor);
void mode2_flavors_render(const mode2_flavors_t *state, float bass_level, uint32_t now_ms,
                          flavor_rgb_t *strip1, flavor_rgb_t *strip2);

#endif
