#include "audio_analysis.h"
#include "config.h"
#include <math.h>
#include <string.h>

#define PI_F 3.14159265358979323846f
_Static_assert(AUDIO_FFT_SIZE >= 16 &&
               (AUDIO_FFT_SIZE & (AUDIO_FFT_SIZE - 1)) == 0,
               "FFT size must be a power of two");

// Static workspace: no heap allocation or large stack frames on the Pico.
static float real[AUDIO_FFT_SIZE], imag[AUDIO_FFT_SIZE];
static float window[AUDIO_FFT_SIZE];
static float twiddle_real[AUDIO_FFT_SIZE / 2], twiddle_imag[AUDIO_FFT_SIZE / 2];
static float window_energy;

void audio_analysis_init(void)
{
    window_energy = 0.0f;
    for (unsigned i = 0; i < AUDIO_FFT_SIZE; ++i) {
        window[i] = 0.5f - 0.5f * cosf(2.0f * PI_F * i / (AUDIO_FFT_SIZE - 1));
        window_energy += window[i] * window[i];
    }
    for (unsigned i = 0; i < AUDIO_FFT_SIZE / 2; ++i) {
        float angle = -2.0f * PI_F * i / AUDIO_FFT_SIZE;
        twiddle_real[i] = cosf(angle);
        twiddle_imag[i] = sinf(angle);
    }
}

float audio_measure_rms(const uint16_t *samples)
{
    float mean = 0.0f;
    for (unsigned i = 0; i < AUDIO_FFT_SIZE; ++i) mean += samples[i];
    mean /= AUDIO_FFT_SIZE;
    float power = 0.0f;
    for (unsigned i = 0; i < AUDIO_FFT_SIZE; ++i) {
        float sample = ((float)samples[i] - mean) / 2048.0f;
        power += sample * sample;
    }
    return sqrtf(power / AUDIO_FFT_SIZE);
}

static void fft(void)
{
    for (unsigned i = 1, j = 0; i < AUDIO_FFT_SIZE; ++i) {
        unsigned bit = AUDIO_FFT_SIZE >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float temp = real[i]; real[i] = real[j]; real[j] = temp;
            temp = imag[i]; imag[i] = imag[j]; imag[j] = temp;
        }
    }
    for (unsigned length = 2; length <= AUDIO_FFT_SIZE; length <<= 1) {
        unsigned half = length / 2;
        unsigned stride = AUDIO_FFT_SIZE / length;
        for (unsigned start = 0; start < AUDIO_FFT_SIZE; start += length) {
            for (unsigned j = 0; j < half; ++j) {
                unsigned a = start + j, b = a + half, w = j * stride;
                float tr = twiddle_real[w] * real[b] - twiddle_imag[w] * imag[b];
                float ti = twiddle_real[w] * imag[b] + twiddle_imag[w] * real[b];
                real[b] = real[a] - tr; imag[b] = imag[a] - ti;
                real[a] += tr; imag[a] += ti;
            }
        }
    }
}

void audio_analyze(const uint16_t *samples, audio_features_t *features)
{
    // Broad bands: bass, low mids, mids, high mids, treble.
    static const float edges[] = {40.0f, 250.0f, 500.0f, 2000.0f, 4000.0f, 8000.0f};
    static const float beat_edges[] = {40, 100, 180, 250, 500, 2000, 4000, 8000};
    float beat_power[AUDIO_BEAT_BANDS] = {0};
    float band_power[5] = {0};
    unsigned band_bins[5] = {0};
    memset(features, 0, sizeof(*features));
    float mean = 0.0f;
    for (unsigned i = 0; i < AUDIO_FFT_SIZE; ++i) mean += samples[i];
    mean /= AUDIO_FFT_SIZE;
    float sum_squares = 0.0f;
    for (unsigned i = 0; i < AUDIO_FFT_SIZE; ++i) {
        float centered = ((float)samples[i] - mean) / 2048.0f;
        sum_squares += centered * centered;
        real[i] = centered * window[i];
        imag[i] = 0.0f;
        if (samples[i] <= 8 || samples[i] >= 4087) ++features->clipped_samples;
    }
    features->rms = sqrtf(sum_squares / AUDIO_FFT_SIZE);
    fft();
    float bass_power = 0.0f, peak_power = 0.0f, rest_power = 0.0f;
    // One-sided spectral power, corrected for Hann window energy.
    float power_scale = 2.0f / (AUDIO_FFT_SIZE * window_energy);
    for (unsigned bin = 1; bin < AUDIO_FFT_SIZE / 2; ++bin) {
        float hz = (float)bin * AUDIO_SAMPLE_RATE / AUDIO_FFT_SIZE;
        float power = (real[bin] * real[bin] + imag[bin] * imag[bin]) * power_scale;
        if (hz >= AUDIO_BASS_MIN_HZ && hz < AUDIO_BASS_MAX_HZ) bass_power += power;
        if (hz >= REST_MIN_HZ && hz < REST_MAX_HZ) rest_power += power;
        for (unsigned band = 0; band < AUDIO_BEAT_BANDS; ++band) {
            if (hz >= beat_edges[band] && hz < beat_edges[band + 1]) {
                beat_power[band] += power;
                break;
            }
        }
        if (hz >= edges[0] && power > peak_power) {
            peak_power = power;
            features->peak_hz = hz;
        }
        for (unsigned band = 0; band < 5; ++band) {
            if (hz >= edges[band] && hz < edges[band + 1]) {
                band_power[band] += power;
                ++band_bins[band];
                break;
            }
        }
    }
    features->bass_rms = sqrtf(bass_power);
    features->rest_rms = sqrtf(rest_power);
    for (unsigned band = 0; band < AUDIO_BEAT_BANDS; ++band)
        features->beat_rms[band] = sqrtf(beat_power[band]);
    for (unsigned band = 0; band < 5; ++band) {
        float level = band_bins[band] ? sqrtf(band_power[band] / band_bins[band]) : 0.0f;
        if (level > features->strongest_band_level) {
            features->strongest_band_level = level;
            features->strongest_band = band;
        }
    }
}
