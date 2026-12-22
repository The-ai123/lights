#ifndef AUDIO_ANALYSIS_H
#define AUDIO_ANALYSIS_H

#include <stdint.h>
#define AUDIO_BEAT_BANDS 7u

typedef struct {
    float rms;                  // DC-removed, unwindowed relative signal level.
    float bass_rms;
    float rest_rms;             // Spectral RMS in REST_MIN_HZ..REST_MAX_HZ only.
    float beat_rms[AUDIO_BEAT_BANDS]; // Ascending bands, split finely in the bass.
    float strongest_band_level; // RMS per FFT bin, normalized across band widths.
    float peak_hz;
    unsigned strongest_band;
    unsigned clipped_samples;
} audio_features_t;

void audio_analysis_init(void);
float audio_measure_rms(const uint16_t *samples);
void audio_analyze(const uint16_t *samples, audio_features_t *features);

#endif
