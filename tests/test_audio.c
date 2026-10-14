// Host tests compile the same analysis and effect code as the firmware.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "audio_analysis.h"
#include "music_mode.h"
#include "config.h"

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
    assert(fabsf(bass.bass_rms - bass.rms) < 0.002f);
    assert(fabsf(bass.peak_hz - 125) < 1);
    assert(bass.strongest_band == 0 && bass.clipped_samples == 0);
    audio_features_t high = tone(3000, 0.2f, 2200);
    assert(high.bass_rms < 0.001f && high.strongest_band == 3);
    assert(fabsf(high.peak_hz - 3000) < 1);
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

static void test_rest_and_speed(void)
{
    music_mode_t mode;
    music_mode_reset(&mode);
    assert(mode.resting);
    audio_features_t active = {.rms = 0.05f, .strongest_band_level = 0.02f};
    music_mode_audio(&mode, &active, 64);
    music_mode_update(&mode, 0.01f, 64);
    assert(!mode.resting && mode.hue > 0);
    audio_features_t silence = {0};
    music_mode_audio(&mode, &silence, 128);
    assert(!mode.resting); // A brief dip is not a rest.
    music_mode_audio(&mode, &silence, 192);
    assert(!mode.resting);
    music_mode_audio(&mode, &silence, 256);
    assert(mode.resting);
    float paused_hue = mode.hue;
    music_mode_update(&mode, 0.01f, 256);
    assert(mode.hue == paused_hue);
    audio_features_t marginal = {.rms = (REST_ENTER_RMS + REST_EXIT_RMS) / 2};
    music_mode_audio(&mode, &marginal, 320);
    assert(mode.resting); // Hysteresis prevents noise from resuming the lights.
    music_mode_audio(&mode, &active, 384);
    assert(!mode.resting && mode.hue == paused_hue);
    music_mode_update(&mode, 0.01f, 384);
    assert(mode.hue > paused_hue);
    music_mode_update(&mode, 0.01f, 384 + AUDIO_STALE_MS);
    assert(mode.resting);

    music_mode_t soft, loud;
    music_mode_reset(&soft); music_mode_reset(&loud);
    audio_features_t stronger = active;
    stronger.strongest_band_level *= 3;
    for (uint32_t now = 64; now <= 640; now += 64) {
        music_mode_audio(&soft, &active, now);
        music_mode_audio(&loud, &stronger, now);
        music_mode_update(&soft, 0.064f, now);
        music_mode_update(&loud, 0.064f, now);
    }
    assert(loud.hue > soft.hue);
    assert(isfinite(loud.hue) && loud.hue >= 0 && loud.hue < 1);
    // Unsigned elapsed times continue working through the millisecond wrap.
    music_mode_reset(&mode);
    music_mode_audio(&mode, &active, UINT32_MAX - 100u);
    music_mode_audio(&mode, &silence, UINT32_MAX - 50u);
    music_mode_audio(&mode, &silence, 100u);
    assert(mode.resting);
}

int main(void)
{
    audio_analysis_init();
    test_spectrum();
    test_bass_and_fade();
    test_rest_and_speed();
    puts("PASS: FFT tones/DC/clipping, bass pulses/fade, rest/hysteresis, speed, stale audio, timer wrap");
    return 0;
}
