// Host tests compile the same analysis and effect code as the firmware.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "audio_analysis.h"
#include "music_mode.h"
#include "config.h"
#include "volume_bar.h"
#include "mode2_flavors.h"
#include "display_status.h"
#include "lcd1602_protocol.h"
#include <string.h>

#define PI_D 3.14159265358979323846
static uint16_t samples[AUDIO_FFT_SIZE];

static audio_features_t tone(float hz, float amplitude, float offset)
{
    for (unsigned i = 0; i < AUDIO_FFT_SIZE; ++i) {
        double value = offset + amplitude * 2048.0 *
            sin(2.0 * PI_D * hz * i / AUDIO_SAMPLE_RATE);
        if (value < 0) value = 0;
        if (value > 4095) value = 4095;
        samples[i] = (uint16_t)lround(value);
    }
    audio_features_t features;
    audio_analyze(samples, &features);
    return features;
}

static void test_spectrum(void)
{
    audio_features_t silence = tone(0, 0, 1730);
    assert(silence.rms == 0 && silence.bass_rms == 0);
    assert(silence.strongest_band_level == 0);
    // Frequencies aligned to FFT bins give analytically known RMS levels.
    audio_features_t bass = tone(125, 0.2f, 1700);
    assert(fabsf(bass.rms - 0.2f / sqrtf(2.0f)) < 0.001f);
    assert(fabsf(audio_measure_rms(samples) - bass.rms) < 0.0001f);
    assert(fabsf(bass.bass_rms - bass.rms) < 0.002f);
    assert(fabsf(bass.peak_hz - 125) < 1);
    assert(bass.strongest_band == 0 && bass.clipped_samples == 0);
    audio_features_t high = tone(3000, 0.2f, 2200);
    assert(high.bass_rms < 0.001f && high.strongest_band == 3);
    assert(fabsf(high.peak_hz - 3000) < 1);
    audio_features_t hiss = tone(6000, 0.4f, 2048);
    assert(hiss.rms > 0.2f && hiss.rest_rms < 0.001f);
    assert(hiss.beat_rms[6] > 0.2f);
    assert(fabsf(bass.rest_rms - bass.rms) < 0.002f);
    audio_features_t twice = tone(3000, 0.4f, 2200);
    assert(fabsf(twice.strongest_band_level / high.strongest_band_level - 2) < 0.01f);
    audio_features_t clipped = tone(125, 1.5f, 2048);
    assert(clipped.clipped_samples > 0);
    // Off-bin tone checks spectral leakage/windowing and bass integration.
    bass = tone(103, 0.2f, 1900);
    assert(fabsf(bass.bass_rms - 0.2f / sqrtf(2.0f)) < 0.003f);
    assert(fabsf(bass.peak_hz - 103) <= (float)AUDIO_SAMPLE_RATE / AUDIO_FFT_SIZE);
}

static void test_bass_and_fade(void)
{
    music_mode_t mode;
    music_mode_reset(&mode);
    audio_features_t bass = tone(125, 0.2f, 2048);
    music_mode_audio(&mode, &bass, 64);
    music_mode_update(&mode, 0.01f, 64);
    assert(!mode.resting && mode.red_level == 1.0f);
    music_mode_update(&mode, 0.05f, 114);
    assert(fabsf(mode.red_level - 0.8f) < 0.001f);
    // A held note must fade rather than repeatedly flash.
    for (uint32_t now = 128; now <= 512; now += 64) {
        music_mode_audio(&mode, &bass, now);
        music_mode_update(&mode, 0.064f, now);
    }
    assert(mode.red_level == 0);
    audio_features_t silence = {0};
    music_mode_audio(&mode, &silence, 576);
    music_mode_audio(&mode, &bass, 640);
    music_mode_update(&mode, 0.01f, 640);
    assert(mode.red_level == 1);
    // Treble alone never drives the red bass strip.
    music_mode_reset(&mode);
    audio_features_t high = tone(3000, 0.2f, 2048);
    music_mode_audio(&mode, &high, 64);
    music_mode_update(&mode, 0.01f, 64);
    assert(mode.red_level == 0);
}

static void feed(music_mode_t *mode, const audio_features_t *features,
                 uint32_t *now, unsigned frames)
{
    for (unsigned i = 0; i < frames; ++i) {
        *now += 64;
        music_mode_audio(mode, features, *now);
        music_mode_update(mode, 0.064f, *now);
    }
}

static void test_rest_and_speed(void)
{
    music_mode_t mode;
    music_mode_reset(&mode);
    uint32_t now = 0;
    audio_features_t active = {.rms = 0.05f, .rest_rms = 0.05f, .strongest_band_level = 0.02f};
    audio_features_t silence = {0};
    audio_features_t residual = {.rms = 0.04f, .rest_rms = 0.01f};
    feed(&mode, &active, &now, 10);
    assert(!mode.resting);
    // One quiet frame is averaged out; it must not blank the rainbow.
    feed(&mode, &silence, &now, 1);
    assert(!mode.resting);
    feed(&mode, &active, &now, 4);
    // Several low filtered frames trigger despite high unfiltered RMS.
    feed(&mode, &residual, &now, REST_AVERAGE_FRAMES);
    assert(mode.resting && mode.timed_rest);
    float paused = mode.hue;
    feed(&mode, &residual, &now, 2);
    assert(mode.resting && mode.hue == paused);
    feed(&mode, &active, &now, REST_AVERAGE_FRAMES);
    assert(!mode.resting && mode.hue != paused);

    // Loud high-frequency content alone cannot wake the rainbow.
    music_mode_reset(&mode);
    audio_features_t hiss = tone(6000, 0.4f, 2048);
    feed(&mode, &hiss, &now, 8);
    assert(mode.resting && mode.rest_average < REST_ENTER_RMS);

    // Timeout resumes and continued quiet cannot immediately retrigger.
    music_mode_reset(&mode);
    feed(&mode, &active, &now, 10);
    feed(&mode, &silence, &now, REST_AVERAGE_FRAMES);
    assert(mode.resting);
    uint32_t rest_started = mode.rest_started_ms;
    while ((uint32_t)(now - rest_started) < REST_TIMEOUT_MS) {
        feed(&mode, &silence, &now, 1);
        if ((uint32_t)(now - rest_started) < REST_TIMEOUT_MS) assert(mode.resting);
    }
    assert(!mode.resting);
    feed(&mode, &silence, &now, 10);
    assert(!mode.resting);
    feed(&mode, &active, &now, 3);
    feed(&mode, &silence, &now, 3);
    assert(mode.resting);
    music_mode_update(&mode, 0.01f, now + REST_TIMEOUT_MS);
    assert(mode.resting && !mode.timed_rest);

    // Gradual silence is still caught by the absolute fallback.
    music_mode_reset(&mode);
    feed(&mode, &active, &now, 10);
    audio_features_t gradual = active;
    for (unsigned i = 0; i < 35; ++i) {
        gradual.rest_rms *= 0.9f;
        feed(&mode, &gradual, &now, 1);
        if (mode.resting) break;
    }
    assert(mode.resting);

    music_mode_t soft, loud;
    music_mode_reset(&soft); music_mode_reset(&loud);
    audio_features_t stronger = active;
    stronger.strongest_band_level *= 3;
    uint32_t soft_time = 0, loud_time = 0;
    feed(&soft, &active, &soft_time, 10);
    feed(&loud, &stronger, &loud_time, 10);
    assert(loud.hue > soft.hue);
    assert(isfinite(loud.hue) && loud.hue >= 0 && loud.hue < 1);
    now = UINT32_MAX - 200u;
    music_mode_reset(&mode);
    feed(&mode, &active, &now, 3);
    feed(&mode, &silence, &now, 3);
    assert(mode.resting);
}

static void test_adaptive_beats(void)
{
    music_mode_t mode;
    music_mode_reset(&mode);
    uint32_t now = 0;
    audio_features_t silent = {0};
    audio_features_t simultaneous = {.rest_rms = 0.05f};
    simultaneous.beat_rms[0] = 0.02f; // Weak low beat.
    simultaneous.beat_rms[1] = 0.15f; // Much louder higher bass.
    for (unsigned hit = 0; hit < 5; ++hit) {
        feed(&mode, &simultaneous, &now, 1);
        assert(mode.red_level == 1);
        feed(&mode, &silent, &now, 7);
    }
    assert(mode.selected_beat_band == 0);
    assert(mode.beat[0].consistent_hits >= BEAT_CONSISTENT_HITS);

    // Sustained tones do not repeatedly trigger; sensitivity follows level.
    audio_features_t sustained = simultaneous;
    sustained.beat_rms[1] = 0;
    feed(&mode, &sustained, &now, 20);
    assert(mode.red_level == 0);
    feed(&mode, &silent, &now, 50);
    audio_features_t quiet_beat = {.rest_rms = 0.01f};
    quiet_beat.beat_rms[0] = 0.006f; // Below the old fixed 0.010 floor.
    feed(&mode, &quiet_beat, &now, 1);
    assert(mode.red_level == 1);

    // High-band attacks cannot bypass the cap. It rises exactly one band
    // after each five-second interval without a detected pulse.
    music_mode_reset(&mode);
    now = 0;
    audio_features_t high = tone(6000, 0.3f, 2048);
    feed(&mode, &high, &now, 1);
    assert(mode.red_level == 0);
    assert(mode.beat_band_limit == 3);
    for (unsigned limit = 4; limit <= AUDIO_BEAT_BANDS; ++limit) {
        uint32_t step_started = mode.beat_search_step_ms;
        while (mode.beat_band_limit < limit) {
            feed(&mode, &silent, &now, 1);
            if ((uint32_t)(now - step_started) < BEAT_FALLBACK_MS)
                assert(mode.beat_band_limit == limit - 1);
        }
        assert(mode.beat_band_limit == limit);
        assert((uint32_t)(now - step_started) >= BEAT_FALLBACK_MS);
        feed(&mode, &high, &now, 1);
        if (limit < AUDIO_BEAT_BANDS) assert(mode.red_level == 0);
    }
    assert(mode.red_level == 1 && mode.selected_beat_band == 6);
    assert(mode.resting);
    for (unsigned hit = 0; hit < 4; ++hit) {
        feed(&mode, &silent, &now, 7);
        feed(&mode, &high, &now, 1);
        assert(mode.red_level == 1);
    }
    // A consistent lower beat regains priority even while treble keeps hitting.
    for (unsigned hit = 0; hit < 5; ++hit) {
        feed(&mode, &silent, &now, 7);
        audio_features_t both = high;
        both.beat_rms[0] = 0.03f;
        feed(&mode, &both, &now, 1);
    }
    assert(mode.selected_beat_band == 0);
    assert(mode.beat_band_limit == 3);
    // Regular bass keeps the cap closed even over several fallback intervals.
    for (unsigned hit = 0; hit < 25; ++hit) {
        feed(&mode, &silent, &now, 7);
        feed(&mode, &simultaneous, &now, 1);
        assert(mode.beat_band_limit == 3 && mode.red_level == 1);
    }
    // Timer wrap does not open the initial bass-only cap early.
    music_mode_reset(&mode);
    now = UINT32_MAX - 100u;
    feed(&mode, &silent, &now, 1);
    feed(&mode, &silent, &now, BEAT_FALLBACK_MS / 64);
    assert(mode.beat_band_limit == 3);
    feed(&mode, &silent, &now, 1);
    assert(mode.beat_band_limit == 4);
    // Irregular attacks do not earn consistent-rhythm status.
    music_mode_reset(&mode);
    feed(&mode, &quiet_beat, &now, 1);
    feed(&mode, &silent, &now, 3);
    feed(&mode, &quiet_beat, &now, 1);
    feed(&mode, &silent, &now, 10);
    feed(&mode, &quiet_beat, &now, 1);
    feed(&mode, &silent, &now, 4);
    feed(&mode, &quiet_beat, &now, 1);
    assert(mode.beat[0].consistent_hits < BEAT_CONSISTENT_HITS);
}

static void test_relative_brightness(void)
{
    music_mode_t mode;
    music_mode_reset(&mode);
    uint32_t now = 0;
    audio_features_t normal = {.rest_rms = 0.05f, .rms = 0.05f};
    feed(&mode, &normal, &now, 10);
    assert(fabsf(mode.song_rms - 0.05f) < 0.0001f);
    assert(mode.brightness == 1.0f);

    audio_features_t lower = {.rest_rms = 0.035f, .rms = 0.035f};
    feed(&mode, &lower, &now, 5);
    assert(!mode.resting && mode.brightness > 0.0f && mode.brightness < 0.85f);
    float expected = (mode.rest_average - REST_ENTER_RMS) /
                     (mode.song_rms - REST_ENTER_RMS);
    assert(fabsf(mode.brightness - expected) < 0.001f);
    // Broadband/high-frequency volume cannot increase filtered brightness.
    lower.rms = 0.9f;
    lower.strongest_band_level = 0.9f;
    feed(&mode, &lower, &now, 1);
    assert(mode.brightness < 0.85f);
    feed(&mode, &normal, &now, 4);
    assert(mode.brightness == 1.0f);
    audio_features_t louder = {.rest_rms = 0.1f, .rms = 0.1f};
    feed(&mode, &louder, &now, 4);
    assert(mode.brightness == 1.0f);
    float previous_reference = mode.song_rms;
    feed(&mode, &louder, &now, 40);
    assert(mode.song_rms > previous_reference);

    // Neither silence nor high-frequency noise learns a new full-bright level.
    audio_features_t hiss = tone(6000, 0.4f, 2048);
    feed(&mode, &hiss, &now, 3);
    float held_reference = mode.song_rms;
    feed(&mode, &hiss, &now, REST_TIMEOUT_MS / 64 + 10);
    assert(!mode.resting && mode.brightness == 0.0f);
    assert(fabsf(mode.song_rms - held_reference) < 0.0001f);

    // A sustained quieter playback level eventually becomes the new normal.
    audio_features_t quiet_track = {.rest_rms = 0.015f, .rms = 0.015f};
    feed(&mode, &quiet_track, &now, SONG_RELEARN_MS / 64 + 20);
    assert(mode.song_rms < 0.02f && mode.brightness > 0.99f);
    music_mode_update(&mode, 0.01f, now + AUDIO_STALE_MS);
    assert(mode.brightness == 0.0f && !mode.have_song_reference);
    music_mode_reset(&mode);
    assert(mode.brightness == 0.0f && !mode.have_song_reference);
}

static void test_blue_mode(void)
{
    music_mode_t blue, rainbow;
    music_mode_reset_blue(&blue);
    music_mode_reset(&rainbow);
    uint32_t now = 0;
    audio_features_t normal = {.rest_rms = 0.05f, .rms = 0.05f};
    feed(&blue, &normal, &now, 10);
    assert(blue.blue_mode && fabsf(blue.brightness - BLUE_BRIGHTNESS_AT_AVERAGE) < 0.0001f);
    audio_features_t half = {.rest_rms = 0.025f};
    feed(&blue, &half, &now, 5);
    assert(fabsf(blue.brightness - BLUE_BRIGHTNESS_AT_AVERAGE * 0.5f) < 0.03f);
    assert(fabsf(blue.brightness - BLUE_BRIGHTNESS_AT_AVERAGE * blue.rest_average / blue.song_rms) < 0.001f);
    // Quiet passages dim continuously instead of being blanked by mode 2's rest gate.
    audio_features_t quiet = {.rest_rms = 0.015f};
    feed(&blue, &quiet, &now, 4);
    assert(blue.resting && blue.brightness > 0.0f);
    feed(&blue, &normal, &now, 6);
    audio_features_t twice = {.rest_rms = blue.song_rms * 2.0f};
    feed(&blue, &twice, &now, 4);
    assert(blue.brightness > 0.85f && blue.brightness <= 1.0f);
    audio_features_t loud = {.rest_rms = 0.2f};
    feed(&blue, &loud, &now, 4);
    assert(blue.brightness == 1.0f);
    audio_features_t hiss = tone(6000, 0.4f, 2048);
    feed(&blue, &hiss, &now, 12);
    assert(blue.brightness == 0.0f);

    // Both modes retain the same detector/cap; mode 3 keeps its red tail longer.
    music_mode_reset_blue(&blue);
    uint32_t blue_time = 0, rainbow_time = 0;
    audio_features_t silent = {0};
    audio_features_t bass = normal;
    bass.beat_rms[0] = 0.02f;
    for (unsigned frame = 0; frame < 96; ++frame) {
        const audio_features_t *input = frame % 8 == 0 ? &bass : &silent;
        feed(&blue, input, &blue_time, 1);
        feed(&rainbow, input, &rainbow_time, 1);
        assert(blue.red_level >= rainbow.red_level);
        if (frame % 8 == 0) assert(blue.red_level == 1.0f && rainbow.red_level == 1.0f);
        assert(blue.selected_beat_band == rainbow.selected_beat_band);
        assert(blue.beat_band_limit == rainbow.beat_band_limit);
    }
    music_mode_update(&blue, 0.01f, blue_time + AUDIO_STALE_MS);
    assert(blue.brightness == 0 && !blue.have_song_reference);
    music_mode_reset(&blue);
    assert(!blue.blue_mode);

    // Mode 3 uses the 30-second time constant; mode 2 keeps its 3-second one.
    music_mode_reset_blue(&blue);
    music_mode_reset(&rainbow);
    blue_time = rainbow_time = 0;
    feed(&blue, &normal, &blue_time, 10);
    feed(&rainbow, &normal, &rainbow_time, 10);
    float old_power = blue.song_power;
    feed(&blue, &loud, &blue_time, 1);
    float dt = 0.064f;
    float expected = old_power + dt / (BLUE_SONG_AVERAGE_SECONDS + dt) *
        (loud.rest_rms * loud.rest_rms - old_power);
    assert(fabsf(blue.song_power - expected) < 0.000001f);
    feed(&rainbow, &loud, &rainbow_time, 1);
    assert(rainbow.song_power > blue.song_power);

    // Fresh blue attacks remain immediate; only downward changes are slowed.
    music_mode_reset_blue(&blue);
    blue_time = 0;
    feed(&blue, &normal, &blue_time, 10);
    audio_features_t accent = {.rest_rms = 0.0625f}; // 1.25x room level.
    feed(&blue, &accent, &blue_time, 1);
    float accent_level = fminf(1.0f, BLUE_BRIGHTNESS_AT_AVERAGE + BLUE_VOLUME_CONTRAST * 0.25f);
    assert(fabsf(blue.brightness - accent_level) < 0.02f);
    feed(&blue, &loud, &blue_time, 1);
    assert(blue.brightness == 1.0f);
    feed(&blue, &silent, &blue_time, 1);
    assert(blue.brightness > 0.8f && blue.brightness < 1.0f);
    assert(blue.rest_average > REST_EXIT_RMS);
    feed(&blue, &silent, &blue_time, 10);
    assert(blue.brightness == 0.0f);

    // The same relative accent responds equally in quiet and loud rooms.
    music_mode_t louder_room;
    music_mode_reset_blue(&louder_room);
    music_mode_reset_blue(&blue);
    blue_time = 0;
    uint32_t room_time = 0;
    audio_features_t room_normal = {.rest_rms = 0.10f};
    audio_features_t room_accent = {.rest_rms = 0.125f};
    feed(&blue, &normal, &blue_time, 10);
    feed(&louder_room, &room_normal, &room_time, 10);
    feed(&blue, &accent, &blue_time, 1);
    feed(&louder_room, &room_accent, &room_time, 1);
    assert(fabsf(blue.brightness - louder_room.brightness) < 0.0001f);

    // Verify each configured downward rate and immediate upward interruption.
    music_mode_reset_blue(&blue);
    blue.have_audio = true;
    blue.last_audio_ms = 100;
    blue.brightness = blue.red_level = 1.0f;
    blue.brightness_target = 0.2f;
    music_mode_update(&blue, 0.1f, 100);
    assert(fabsf(blue.brightness - (1.0f - 0.1f / BLUE_RELEASE_SECONDS)) < 0.0001f);
    assert(fabsf(blue.red_level - (1.0f - 0.1f / MODE2_BASS_FADE_SECONDS)) < 0.0001f);
    blue.brightness_target = 1.0f;
    music_mode_update(&blue, 0.01f, 110);
    assert(blue.brightness == 1.0f);
}

static void test_additive_bass(void)
{
    music_mode_t pulse, additive;
    music_mode_reset_blue(&pulse);       // Mode 2: preserved old mode 3.
    music_mode_reset_additive(&additive); // Mode 3: additive red envelope.
    uint32_t pulse_time = 0, add_time = 0;
    audio_features_t hit = {.rest_rms = 0.05f};
    hit.beat_rms[0] = 0.03f;
    audio_features_t silent = {0};
    float previous_peak = 0;
    for (unsigned beat = 0; beat < 12; ++beat) {
        float before = additive.red_level;
        feed(&pulse, &hit, &pulse_time, 1);
        feed(&additive, &hit, &add_time, 1);
        float expected = fminf(1.0f, before + MODE3_BASS_HIT_ADD);
        assert(fabsf(additive.red_level - expected) < 0.0001f);
        if (beat == 0) assert(additive.red_level == MODE3_BASS_HIT_ADD);
        assert(additive.red_level >= previous_peak);
        previous_peak = additive.red_level;
        assert(pulse.red_level == 1.0f);
        assert(pulse.selected_beat_band == additive.selected_beat_band);
        assert(pulse.beat_band_limit == additive.beat_band_limit);
        assert(pulse.brightness == additive.brightness);
        for (unsigned frame = 0; frame < 3; ++frame) {
            float old = additive.red_level;
            feed(&pulse, &silent, &pulse_time, 1);
            feed(&additive, &silent, &add_time, 1);
            expected = fmaxf(0.0f, old - 0.064f *
                (MODE3_BASS_DECAY_FLAT + MODE3_BASS_DECAY_FRACTION * old));
            assert(fabsf(additive.red_level - expected) < 0.0001f);
            assert(pulse.brightness == additive.brightness);
        }
    }
    assert(previous_peak == 1.0f);
    feed(&additive, &silent, &add_time, 100);
    assert(additive.red_level == 0.0f);

    // Percentage is of current brightness; flat + percentage is a per-second rate.
    music_mode_reset_additive(&additive);
    additive.have_audio = true;
    additive.last_audio_ms = 100;
    additive.red_level = 0.5f;
    music_mode_update(&additive, 0.1f, 100);
    assert(fabsf(additive.red_level - (0.5f - 0.1f *
        (MODE3_BASS_DECAY_FLAT + MODE3_BASS_DECAY_FRACTION * 0.5f))) < 0.0001f);
    music_mode_update(&additive, 10.0f, 100);
    assert(additive.red_level == 0.0f);
    music_mode_reset_blue(&additive);
    assert(additive.blue_mode && !additive.additive_bass && additive.red_level == 0);
}

static void test_mode2_flavors(void)
{
    mode2_flavors_t state;
    flavor_rgb_t first, second;
    mode2_flavors_reset(&state, 0, 12345);
    assert(state.selected == FLAVOR_SOLID_BLUE);
    assert(mode2_flavors_pause_ms(&state, MODE2_FLAVOR_MIN_MS) == MODE2_FLAVOR_PAUSE_START_MS);
    assert(mode2_flavors_pause_ms(&state, MODE2_FLAVOR_MAX_MS) == MODE2_FLAVOR_PAUSE_END_MS);
    uint32_t midpoint = (MODE2_FLAVOR_MIN_MS + MODE2_FLAVOR_MAX_MS) / 2;
    assert(mode2_flavors_pause_ms(&state, midpoint) ==
        (MODE2_FLAVOR_PAUSE_START_MS + MODE2_FLAVOR_PAUSE_END_MS) / 2);

    // No change during lockout, even after a long pause.
    mode2_flavors_beat(&state, 1000);
    mode2_flavors_beat(&state, MODE2_FLAVOR_MIN_MS - 1);
    assert(state.changes == 0);
    mode2_flavors_beat(&state, MODE2_FLAVOR_MIN_MS + 1);
    assert(state.changes == 0);

    // A two-second gap is too short early, but 1.5 seconds qualifies late.
    mode2_flavors_beat(&state, MODE2_FLAVOR_MIN_MS + 2001);
    assert(state.changes == 0);
    mode2_flavors_reset(&state, 0, 123);
    uint32_t late = MODE2_FLAVOR_MAX_MS - 10000;
    for (uint32_t now = 0; now <= late; now += 500) mode2_flavors_beat(&state, now);
    assert(state.changes == 0);
    mode2_flavors_beat(&state, late + 1500);
    assert(state.changes == 1);

    // A rest does not change flavor until its falling edge (the next bass hit).
    mode2_flavors_reset(&state, 0, 12);
    mode2_flavors_beat(&state, 1000);
    uint32_t resumed = MODE2_FLAVOR_MIN_MS + MODE2_FLAVOR_PAUSE_START_MS + 1;
    mode2_flavors_update(&state, resumed - 1, true);
    assert(state.resting && state.changes == 0);
    mode2_flavors_beat(&state, resumed);
    assert(state.changes == 1 && state.selected != FLAVOR_SOLID_BLUE && !state.resting);
    mode2_flavors_beat(&state, resumed + 500);
    assert(state.changes == 1);

    // Continuing beats cannot bypass the maximum flavor duration.
    mode2_flavors_reset(&state, 0, 42);
    for (uint32_t now = 0; now < MODE2_FLAVOR_MAX_MS; now += 500)
        mode2_flavors_beat(&state, now);
    assert(state.changes == 0);
    mode2_flavors_update(&state, MODE2_FLAVOR_MAX_MS, true);
    assert(state.changes == 1 && state.started_ms == MODE2_FLAVOR_MAX_MS);
    mode2_flavors_update(&state, MODE2_FLAVOR_MAX_MS, true);
    assert(state.changes == 1);

    // Startup silence / missing capture is not a resumed musical rest.
    mode2_flavors_reset(&state, 0, 42);
    mode2_flavors_beat(&state, MODE2_FLAVOR_MIN_MS + 1);
    assert(state.changes == 0);
    mode2_flavors_update(&state, resumed, false);
    mode2_flavors_beat(&state, resumed + MODE2_FLAVOR_PAUSE_START_MS);
    assert(state.changes == 0);
    mode2_flavors_update(&state, MODE2_FLAVOR_MAX_MS, false);
    assert(state.changes == 1);

    // The randomized speed is chosen only on selection, not on updates/renders.
    mode2_flavors_select(&state, FLAVOR_RAINBOW, 200000);
    float speed = state.rainbow_speed;
    assert(speed >= MODE2_RAINBOW_MIN_SPEED && speed <= MODE2_RAINBOW_MAX_SPEED);
    for (unsigned i = 0; i < 100; ++i) {
        mode2_flavors_update(&state, 200000 + i * 10, true);
        mode2_flavors_render(&state, 0.3f, 200000 + i * 10, &first, &second);
        assert(state.rainbow_speed == speed);
        assert(first.r == 0.3f && first.g == 0 && first.b == 0);
        assert(second.r >= 0 && second.r <= 1 && second.g >= 0 && second.g <= 1 &&
               second.b >= 0 && second.b <= 1);
    }
    mode2_flavors_select(&state, FLAVOR_ALTERNATE_BASS, 201000);
    mode2_flavors_render(&state, 1, 201000, &first, &second);
    assert(first.r == 0 && second.r == 0 && second.b == 0);
    mode2_flavors_beat(&state, 201000);
    mode2_flavors_render(&state, 1, 201000, &first, &second);
    assert(first.r == 1 && second.r == 0);
    mode2_flavors_beat(&state, 201100);
    mode2_flavors_render(&state, 1, 201100, &first, &second);
    assert(fabsf(first.r - (1 - 0.1f / MODE2_BASS_FADE_SECONDS)) < 0.0001f);
    assert(second.r == 1 && second.g == 0 && second.b == 0);
    mode2_flavors_beat(&state, 201200);
    mode2_flavors_render(&state, 1, 201200, &first, &second);
    assert(first.r == 1 && second.r > 0 && second.r < 1);
    mode2_flavors_render(&state, 1, 202000, &first, &second);
    assert(first.r == 0 && second.r == 0);
    mode2_flavors_update(&state, 202000, false);
    mode2_flavors_render(&state, 1, 202000, &first, &second);
    assert(first.r == 0 && second.r == 0);
    mode2_flavors_select(&state, FLAVOR_SOLID_BLUE, 203000);
    mode2_flavors_render(&state, 0.3f, 203000, &first, &second);
    assert(first.r == 0.3f && second.b == MODE2_SOLID_BLUE_LEVEL);
    mode2_flavors_select(&state, FLAVOR_ALTERNATE_BASS, 203100);
    mode2_flavors_beat(&state, 203100);
    mode2_flavors_render(&state, 1, 203100, &first, &second);
    assert(first.r == 1 && second.r == 0); // Reselection starts at strip 1.

    mode2_flavors_select(&state, FLAVOR_PURPLE_FADE, 204000);
    mode2_flavors_render(&state, 0.3f, 204000, &first, &second);
    assert(fabsf(second.b - MODE2_PURPLE_MIN_LEVEL) < 0.0001f && second.g == 0);
    mode2_flavors_render(&state, 0.3f, 204000 + (uint32_t)(state.purple_period_seconds * 500), &first, &second);
    assert(fabsf(second.b - MODE2_PURPLE_MAX_LEVEL) < 0.0001f);
    assert(second.r == second.b * 0.5f);
    for (unsigned i = 0; i < 100; ++i) {
        mode2_flavor_t previous = state.selected;
        mode2_flavors_change(&state, 210000 + i);
        assert(state.selected != previous);
        assert(state.selected != FLAVOR_ALTERNATE_BASS);
    }

    // All age and pause checks survive uint32 millisecond wrap.
    uint32_t start = UINT32_MAX - 20000u;
    mode2_flavors_reset(&state, start, 12);
    mode2_flavors_beat(&state, start + 1000u);
    mode2_flavors_beat(&state, start + resumed);
    assert(state.changes == 1);
}

static void test_purple_tempo_and_fixed_alternating(void)
{
    mode2_flavors_t state;
    flavor_rgb_t first, second;
    mode2_flavors_reset(&state, 0, 123);
    for (uint32_t now = 0; now <= 2000; now += 500)
        mode2_flavors_beat(&state, now);
    assert(state.interval_count == 4);
    assert(fabsf(state.purple_period_seconds - 5.0f) < 0.0001f);
    mode2_flavors_select(&state, FLAVOR_PURPLE_FADE, 2000);
    mode2_flavors_render(&state, 0, 2000, &first, &second);
    assert(second.r == 0 && second.b == 0);
    mode2_flavors_render(&state, 0, 4500, &first, &second);
    assert(fabsf(second.b - MODE2_PURPLE_MAX_LEVEL) < 0.0001f);
    mode2_flavors_render(&state, 0, 7000, &first, &second);
    assert(second.b < 0.0001f);

    // Updating the inferred period preserves the current fade phase.
    mode2_flavors_update(&state, 3000, true);
    mode2_flavors_render(&state, 0, 3000, &first, &second);
    float before = second.b;
    mode2_flavors_beat(&state, 3000);
    mode2_flavors_render(&state, 0, 3000, &first, &second);
    assert(fabsf(before - second.b) < 0.0001f);
    assert(fabsf(state.purple_period_seconds - 6.25f) < 0.0001f);

    // Rolling window drops the oldest interval, using the last five pulses.
    mode2_flavors_reset(&state, 0, 123);
    const uint32_t times[] = {0, 100, 300, 600, 1000, 1500};
    for (unsigned i = 0; i < 6; ++i) mode2_flavors_beat(&state, times[i]);
    assert(fabsf(state.purple_period_seconds - 3.5f) < 0.0001f);
    mode2_flavors_beat(&state, 1500 + BEAT_MAX_INTERVAL_MS + 1);
    assert(state.interval_count == 0); // Musical pauses do not slow the estimate.

    mode2_flavors_reset_alternating(&state, 0);
    mode2_flavors_beat(&state, 0);
    mode2_flavors_update(&state, MODE2_FLAVOR_MAX_MS + 1000, true);
    mode2_flavors_beat(&state, MODE2_FLAVOR_MAX_MS + 1000);
    assert(state.selected == FLAVOR_ALTERNATE_BASS && state.changes == 1);
    mode2_flavors_render(&state, 0, MODE2_FLAVOR_MAX_MS + 1000, &first, &second);
    assert(first.r == 0 && second.r == 1); // Mode 3 never switches flavors.

    uint32_t wrap = UINT32_MAX - 1000u;
    mode2_flavors_reset(&state, wrap, 123);
    for (uint32_t i = 0; i < 5; ++i) mode2_flavors_beat(&state, wrap + i * 500u);
    assert(fabsf(state.purple_period_seconds - 5.0f) < 0.0001f);
}

static void test_rainbow_pulses(void)
{
    mode2_flavors_t state;
    flavor_rgb_t first, second;
    mode2_flavors_reset(&state, 0, 123);
    mode2_flavors_select(&state, FLAVOR_RAINBOW_PULSE, 0);
    mode2_flavors_render(&state, 1, 0, &first, &second);
    assert(first.g == MODE2_RAINBOW_LEVEL);
    assert(second.r == 0 && second.g == 0 && second.b == 0);
    flavor_rgb_t previous = {0};
    for (unsigned i = 0; i < 20; ++i) {
        uint32_t now = i * 100u;
        mode2_flavors_beat(&state, now);
        mode2_flavors_render(&state, 1, now, &first, &second);
        flavor_rgb_t current = second;
        assert(current.r == 1 || current.g == 1 || current.b == 1);
        if (i) {
            assert(current.r != previous.r || current.g != previous.g || current.b != previous.b);
        }
        // Strip 1 follows the steady rainbow regardless of bass hits.
        mode2_flavors_t steady = state;
        steady.visual = FLAVOR_RAINBOW;
        flavor_rgb_t ignored, expected;
        mode2_flavors_render(&steady, 0, now, &ignored, &expected);
        assert(first.r == expected.r && first.g == expected.g && first.b == expected.b);
        mode2_flavors_render(&state, 0, now + 50, &first, &second);
        float level = fmaxf(0, 1 - 0.05f / MODE2_BASS_FADE_SECONDS);
        assert(fabsf(second.r - current.r * level) < 0.0001f);
        assert(fabsf(second.g - current.g * level) < 0.0001f);
        assert(fabsf(second.b - current.b * level) < 0.0001f);
        previous = current;
    }
    mode2_flavors_render(&state, 1, 3000, &first, &second);
    assert(second.r + second.g + second.b == 0);
    assert(first.r + first.g + first.b > 0);
    mode2_flavors_select(&state, FLAVOR_SOLID_BLUE, 3000);
    mode2_flavors_render(&state, 0.3f, 3000, &first, &second);
    assert(first.r == 0.3f && second.b == MODE2_SOLID_BLUE_LEVEL);
    bool found = false;
    for (unsigned i = 0; i < 100; ++i) {
        mode2_flavors_change(&state, 4000 + i);
        if (state.selected == FLAVOR_RAINBOW_PULSE) found = true;
    }
    assert(found); // New flavor participates in mode 2's random pool.
}

static void test_volume_bar(void)
{
    volume_bar_t bar;
    bar_pixel_t pixels[ADDRESSABLE_LED_COUNT];
    volume_bar_reset(&bar);
    volume_bar_audio(&bar, VOLUME_BAR_FLOOR_RMS * 0.5f, 64);
    volume_bar_render(&bar, 64, pixels);
    for (unsigned i = 0; i < ADDRESSABLE_LED_COUNT; ++i)
        assert(pixels[i].r == 0 && pixels[i].g == 0 && pixels[i].b == 0);
    // Deterministic layout and fractional leading pixel.
    bar.level = 1.0f;
    volume_bar_render(&bar, 64, pixels);
    for (unsigned i = 0; i < ADDRESSABLE_LED_COUNT; ++i) {
        unsigned index = VOLUME_BAR_REVERSED ? ADDRESSABLE_LED_COUNT - 1 - i : i;
        assert(pixels[index].b == 0);
        if (i < VOLUME_BAR_GREEN_LEDS) assert(pixels[index].g > 0 && pixels[index].r == 0);
        else if (i < VOLUME_BAR_GREEN_LEDS + VOLUME_BAR_YELLOW_LEDS)
            assert(pixels[index].r > 0 && pixels[index].r == pixels[index].g);
        else assert(pixels[index].r > 0 && pixels[index].g == 0);
    }
    bar.level = 2.5f / ADDRESSABLE_LED_COUNT;
    volume_bar_render(&bar, 64, pixels);
    unsigned first = VOLUME_BAR_REVERSED ? ADDRESSABLE_LED_COUNT - 1 : 0;
    unsigned third = VOLUME_BAR_REVERSED ? ADDRESSABLE_LED_COUNT - 3 : 2;
    unsigned fourth = VOLUME_BAR_REVERSED ? ADDRESSABLE_LED_COUNT - 4 : 3;
    assert(pixels[third].g > 0 && pixels[third].g < pixels[first].g);
    assert(pixels[fourth].g == 0);
    volume_bar_render(&bar, 64 + AUDIO_STALE_MS, pixels);
    for (unsigned i = 0; i < ADDRESSABLE_LED_COUNT; ++i)
        assert(pixels[i].r == 0 && pixels[i].g == 0 && pixels[i].b == 0);
    // Saturation, release smoothing, and unsigned timer wrap.
    volume_bar_reset(&bar);
    volume_bar_audio(&bar, 1.0f, UINT32_MAX - 10);
    assert(bar.level > 0 && bar.level <= 1);
    float previous = bar.level;
    volume_bar_audio(&bar, 0, 53);
    assert(bar.level >= 0 && bar.level < previous);
}

static void test_lcd_status(void)
{
    struct {
        uint8_t before;
        char rows[STATUS_ROWS][STATUS_COLUMNS + 1];
        uint8_t after;
    } guarded = {.before = 0x55, .after = 0xaa};
    display_status_format(1, NULL, false, guarded.rows);
    assert(strncmp(guarded.rows[0], "MODE 1", 6) == 0);
    assert(strncmp(guarded.rows[1], "RAINBOW", 7) == 0);
    display_status_format(2, "alt bass", false, guarded.rows);
    assert(strncmp(guarded.rows[0], "M2 ALT BASS", 11) == 0);
    display_status_format(2, "rainbow", false, guarded.rows);
    assert(strstr(guarded.rows[1], "[S]") == NULL);
    assert(strncmp(guarded.rows[1], "RAINBOW", 7) == 0);
    display_status_format(3, NULL, false, guarded.rows);
    assert(strncmp(guarded.rows[0], "MODE 3", 6) == 0);
    assert(strncmp(guarded.rows[1], "ALT BASS", 8) == 0);
    display_status_format(4, NULL, false, guarded.rows);
    assert(strncmp(guarded.rows[0], "MODE 4 OFF", 10) == 0);
    display_status_format(2, "very long status text that must be clipped", true, guarded.rows);
    for (unsigned row = 0; row < STATUS_ROWS; ++row) assert(strlen(guarded.rows[row]) == STATUS_COLUMNS);
    assert(guarded.before == 0x55 && guarded.after == 0xaa);

    uint8_t bytes[6];
    display_status_format_adc(0, guarded.rows);
    assert(strncmp(guarded.rows[0], "26:   0", 7) == 0);
    display_status_format_adc(4095, guarded.rows);
    assert(strncmp(guarded.rows[0], "26:4095", 7) == 0);
    assert(guarded.rows[0][7] == ' ' && guarded.rows[0][16] == '\0');
    assert(guarded.before == 0x55 && guarded.after == 0xaa);
    lcd1602_encode_byte('A', true, bytes);
    assert((bytes[0] & 0xf0) == 0x40 && (bytes[3] & 0xf0) == 0x10);
    for (unsigned i = 0; i < 6; ++i) {
        assert(bytes[i] & LCD_RS_MASK);
        assert(bytes[i] & LCD_BACKLIGHT_MASK);
        assert(!(bytes[i] & 0x02)); // RW stays low.
        assert((bytes[i] & LCD_ENABLE_MASK) == (i % 3 == 1 ? LCD_ENABLE_MASK : 0));
    }
    lcd1602_encode_byte(0x28, false, bytes);
    assert((bytes[0] & 0xf0) == 0x20 && (bytes[3] & 0xf0) == 0x80);
    for (unsigned i = 0; i < 6; ++i) assert(!(bytes[i] & LCD_RS_MASK));
}

int main(void)
{
    audio_analysis_init();
    test_spectrum();
    test_bass_and_fade();
    test_rest_and_speed();
    test_adaptive_beats();
    test_relative_brightness();
    test_blue_mode();
    test_additive_bass();
    test_mode2_flavors();
    test_purple_tempo_and_fixed_alternating();
    test_rainbow_pulses();
    test_volume_bar();
    test_lcd_status();
    puts("PASS: FFT/filtering, averaged rests, adaptive beats, fallback, relative brightness, gated reference, quieter track relearning, stale audio, timer wrap");
    return 0;
}
