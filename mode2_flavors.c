#include "mode2_flavors.h"
#include "config.h"
#include <math.h>
#include <string.h>

_Static_assert(MODE2_FLAVOR_MAX_MS > MODE2_FLAVOR_MIN_MS, "Invalid flavor duration range");
_Static_assert(MODE2_FLAVOR_PAUSE_START_MS >= MODE2_FLAVOR_PAUSE_END_MS,
               "Invalid flavor pause thresholds");

static const flavor_rgb_t pulse_colors[] = {{0,1,0}, {0,1,1}, {0,0,1}, {1,0,1}};
enum { PULSE_COLOR_COUNT = sizeof(pulse_colors) / sizeof(pulse_colors[0]) };

static uint32_t random_next(mode2_flavors_t *state)
{
    uint32_t value = state->random_state;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    return state->random_state = value;
}

const char *mode2_flavor_name(mode2_flavor_t flavor)
{
    switch (flavor) {
        case FLAVOR_SOLID_BLUE: return "solid blue";
        case FLAVOR_RAINBOW: return "rainbow";
        case FLAVOR_ALTERNATE_BASS: return "alt bass";
        case FLAVOR_PURPLE_FADE: return "purple fade";
        case FLAVOR_RAINBOW_PULSE: return "rainbow pulse";
        default: return "unknown";
    }
}

void mode2_flavors_reset(mode2_flavors_t *state, uint32_t now_ms, uint32_t seed)
{
    memset(state, 0, sizeof(*state));
    state->selected = state->visual = FLAVOR_SOLID_BLUE;
    state->started_ms = now_ms;
    state->visual_started_ms = now_ms;
    state->random_state = seed ? seed : 0x9e3779b9u;
    state->purple_period_seconds = MODE2_PURPLE_PERIOD_SECONDS;
    state->purple_phase_ms = now_ms;
}

void mode2_flavors_reset_alternating(mode2_flavors_t *state, uint32_t now_ms)
{
    mode2_flavors_reset(state, now_ms, 1);
    mode2_flavors_select(state, FLAVOR_ALTERNATE_BASS, now_ms);
    state->fixed_alternating = true;
}

static void advance_purple(mode2_flavors_t *state, uint32_t now_ms)
{
    // Captured audio timestamps can slightly precede the last display update.
    int32_t elapsed = (int32_t)(now_ms - state->purple_phase_ms);
    if (elapsed <= 0) return;
    state->purple_phase = fmodf(state->purple_phase + (float)elapsed /
        (1000.0f * state->purple_period_seconds), 1.0f);
    state->purple_phase_ms = now_ms;
}

void mode2_flavors_select(mode2_flavors_t *state, mode2_flavor_t flavor, uint32_t now_ms)
{
    if ((unsigned)flavor >= FLAVOR_COUNT) return;
    state->selected = flavor;
    state->started_ms = now_ms;
    state->have_beat = state->resting = false;
    ++state->changes;
    state->next_strip2 = false;
    state->pulse_active[0] = state->pulse_active[1] = false;
    state->previous_color = PULSE_COLOR_COUNT;
    state->visual = flavor;
    state->visual_started_ms = now_ms;
    state->purple_phase = 0;
    state->purple_phase_ms = now_ms;
    if (flavor == FLAVOR_RAINBOW || flavor == FLAVOR_RAINBOW_PULSE) {
        float unit = (float)(random_next(state) & 0xffffu) / 65535.0f;
        state->rainbow_speed = MODE2_RAINBOW_MIN_SPEED + unit *
            (MODE2_RAINBOW_MAX_SPEED - MODE2_RAINBOW_MIN_SPEED);
    }
}

void mode2_flavors_change(mode2_flavors_t *state, uint32_t now_ms)
{
    // Uniformly choose from the other choices; no consecutive repeats.
    static const mode2_flavor_t choices[] = {FLAVOR_SOLID_BLUE, FLAVOR_RAINBOW,
                                           FLAVOR_PURPLE_FADE, FLAVOR_RAINBOW_PULSE};
    mode2_flavor_t eligible[sizeof(choices) / sizeof(choices[0])];
    unsigned count = 0;
    for (unsigned i = 0; i < sizeof(choices) / sizeof(choices[0]); ++i)
        if (choices[i] != state->selected) eligible[count++] = choices[i];
    mode2_flavors_select(state, eligible[random_next(state) % count], now_ms);
}

uint32_t mode2_flavors_pause_ms(const mode2_flavors_t *state, uint32_t now_ms)
{
    uint32_t age = now_ms - state->started_ms;
    if (age <= MODE2_FLAVOR_MIN_MS) return MODE2_FLAVOR_PAUSE_START_MS;
    if (age >= MODE2_FLAVOR_MAX_MS) return MODE2_FLAVOR_PAUSE_END_MS;
    uint32_t span = MODE2_FLAVOR_MAX_MS - MODE2_FLAVOR_MIN_MS;
    uint32_t elapsed = age - MODE2_FLAVOR_MIN_MS;
    uint32_t difference = MODE2_FLAVOR_PAUSE_START_MS - MODE2_FLAVOR_PAUSE_END_MS;
    return MODE2_FLAVOR_PAUSE_START_MS - (uint32_t)((uint64_t)difference * elapsed / span);
}

void mode2_flavors_beat(mode2_flavors_t *state, uint32_t now_ms)
{
    advance_purple(state, now_ms);
    if (state->have_tempo_beat) {
        uint32_t interval = now_ms - state->tempo_last_ms;
        if (interval > 0 && interval <= BEAT_MAX_INTERVAL_MS) {
            // Five pulse timestamps span four intervals; retain that window.
            state->interval_sum -= state->beat_intervals[state->interval_index];
            state->beat_intervals[state->interval_index] = interval;
            state->interval_sum += interval;
            state->interval_index = (state->interval_index + 1) % 4;
            if (state->interval_count < 4) ++state->interval_count;
            state->purple_period_seconds = (float)state->interval_sum /
                (float)state->interval_count * 0.001f * MODE2_PURPLE_PULSES_PER_CYCLE;
        } else {
            memset(state->beat_intervals, 0, sizeof(state->beat_intervals));
            state->interval_sum = state->interval_count = state->interval_index = 0;
        }
    }
    state->tempo_last_ms = now_ms;
    state->have_tempo_beat = true;
    uint32_t age = now_ms - state->started_ms;
    bool ended_rest = state->have_beat && age >= MODE2_FLAVOR_MIN_MS &&
        (uint32_t)(now_ms - state->last_beat_ms) >= mode2_flavors_pause_ms(state, now_ms);
    if (!state->fixed_alternating && (age >= MODE2_FLAVOR_MAX_MS || ended_rest))
        mode2_flavors_change(state, now_ms);
    state->last_beat_ms = now_ms;
    state->have_beat = true;
    state->resting = false;
    if (state->selected == FLAVOR_ALTERNATE_BASS || state->selected == FLAVOR_RAINBOW_PULSE) {
        unsigned strip = state->selected == FLAVOR_RAINBOW_PULSE ? 1u :
            (state->next_strip2 ? 1u : 0u);
        if (state->selected == FLAVOR_RAINBOW_PULSE) {
            // Strip 2 flashes a new rainbow color on every bass hit.
            unsigned color = random_next(state) % (state->previous_color < PULSE_COLOR_COUNT ?
                                                   PULSE_COLOR_COUNT - 1 : PULSE_COLOR_COUNT);
            if (color >= state->previous_color) ++color;
            state->pulse_color[strip] = pulse_colors[color];
            state->previous_color = color;
        } else {
            state->pulse_color[strip] = (flavor_rgb_t){1, 0, 0};
        }
        state->pulse_ms[strip] = now_ms;
        state->pulse_active[strip] = true;
        if (state->selected == FLAVOR_ALTERNATE_BASS)
            state->next_strip2 = !state->next_strip2;
    }
}

void mode2_flavors_update(mode2_flavors_t *state, uint32_t now_ms, bool audio_fresh)
{
    advance_purple(state, now_ms);
    if (!state->fixed_alternating && (uint32_t)(now_ms - state->started_ms) >= MODE2_FLAVOR_MAX_MS)
        mode2_flavors_change(state, now_ms);
    if (!audio_fresh) {
        // Capture failure is not a musical pause; require a new beat baseline.
        state->have_beat = state->resting = false;
        state->pulse_active[0] = state->pulse_active[1] = false;
        state->have_tempo_beat = false;
        memset(state->beat_intervals, 0, sizeof(state->beat_intervals));
        state->interval_sum = state->interval_count = state->interval_index = 0;
    } else {
        state->resting = state->have_beat &&
            (uint32_t)(now_ms - state->last_beat_ms) >= mode2_flavors_pause_ms(state, now_ms);
    }
}

static flavor_rgb_t rainbow(float phase)
{
    static const flavor_rgb_t colors[] = {{0,1,0}, {0,1,1}, {0,0,1}, {1,0,1}};
    // Match the existing cool-hue rainbow; return at the same speed.
    float position = phase < 0.5f ? phase * 6.0f : (1.0f - phase) * 6.0f;
    unsigned segment = (unsigned)position;
    if (segment > 2) segment = 2;
    float fraction = position - segment;
    flavor_rgb_t a = colors[segment], b = colors[segment + 1];
    return (flavor_rgb_t){(a.r + fraction * (b.r - a.r)) * MODE2_RAINBOW_LEVEL,
                         (a.g + fraction * (b.g - a.g)) * MODE2_RAINBOW_LEVEL,
                         (a.b + fraction * (b.b - a.b)) * MODE2_RAINBOW_LEVEL};
}

void mode2_flavors_render(const mode2_flavors_t *state, float bass_level, uint32_t now_ms,
                          flavor_rgb_t *strip1, flavor_rgb_t *strip2)
{
    float seconds = (float)(uint32_t)(now_ms - state->visual_started_ms) / 1000.0f;
    if (state->visual == FLAVOR_ALTERNATE_BASS || state->visual == FLAVOR_RAINBOW_PULSE) {
        float levels[2] = {0, 0};
        for (unsigned i = 0; i < 2; ++i) {
            if (state->pulse_active[i]) {
                float age_seconds = (float)(uint32_t)(now_ms - state->pulse_ms[i]) / 1000.0f;
                levels[i] = fmaxf(0.0f, 1.0f - age_seconds / MODE2_BASS_FADE_SECONDS);
            }
        }
        *strip1 = (flavor_rgb_t){state->pulse_color[0].r * levels[0],
                               state->pulse_color[0].g * levels[0],
                               state->pulse_color[0].b * levels[0]};
        *strip2 = (flavor_rgb_t){state->pulse_color[1].r * levels[1],
                               state->pulse_color[1].g * levels[1],
                               state->pulse_color[1].b * levels[1]};
        if (state->visual == FLAVOR_RAINBOW_PULSE)
            *strip1 = rainbow(fmodf(seconds * state->rainbow_speed, 1.0f));
        return;
    }
    bass_level = fminf(1.0f, fmaxf(0.0f, bass_level));
    flavor_rgb_t bass = {bass_level, 0, 0};
    flavor_rgb_t visual = {0, 0, MODE2_SOLID_BLUE_LEVEL};
    switch (state->visual) {
        case FLAVOR_RAINBOW:
            visual = rainbow(fmodf(seconds * state->rainbow_speed, 1.0f));
            break;
        case FLAVOR_PURPLE_FADE: {
            int32_t elapsed = (int32_t)(now_ms - state->purple_phase_ms);
            float phase = fmodf(state->purple_phase + (elapsed > 0 ? (float)elapsed /
                (1000.0f * state->purple_period_seconds) : 0.0f), 1.0f);
            float triangle = 1.0f - fabsf(2.0f * phase - 1.0f);
            float smooth = triangle * triangle * (3.0f - 2.0f * triangle);
            float level = MODE2_PURPLE_MIN_LEVEL + smooth *
                (MODE2_PURPLE_MAX_LEVEL - MODE2_PURPLE_MIN_LEVEL);
            visual = (flavor_rgb_t){level * 0.5f, 0, level};
            break;
        }
        default: break;
    }
    *strip1 = bass;
    *strip2 = visual;
}
