#ifndef AUDIO_ANALYSIS_H
#define AUDIO_ANALYSIS_H

#include <stdint.h>

typedef struct {
    float rms;                  // DC-removed, unwindowed relative signal level.
    float bass_rms;
    float strongest_band_level; // RMS per FFT bin, normalized across band widths.
    float peak_hz;
    unsigned strongest_band;
    unsigned clipped_samples;
} audio_features_t;

void audio_analysis_init(void);
void audio_analyze(const uint16_t *samples, audio_features_t *features);

#endif
