#include "music_mode.h"
#include "config.h"
#include <math.h>
#include <string.h>

void music_mode_reset(music_mode_t *mode)
{
    memset(mode, 0, sizeof(*mode));
    mode->resting = true;
}

void music_mode_audio(music_mode_t *mode, const audio_features_t *features, uint32_t now_ms)
{
    float frame_dt = (float)AUDIO_FFT_SIZE / AUDIO_SAMPLE_RATE;
    if (mode->have_audio) {
        frame_dt = (float)(uint32_t)(now_ms - mode->last_audio_ms) / 1000.0f;
    }
    mode->last_audio_ms = now_ms;
    mode->have_audio = true;

    if (mode->resting) {
        if (features->rms >= REST_EXIT_RMS) {
            mode->resting = false;
            mode->quiet_pending = false;
        }
    } else if (features->rms < REST_ENTER_RMS) {
        if (!mode->quiet_pending) {
            mode->quiet_pending = true;
            mode->quiet_since_ms = now_ms;
        } else if ((uint32_t)(now_ms - mode->quiet_since_ms) >= REST_HOLD_MS) {
            mode->resting = true;
        }
    } else {
        mode->quiet_pending = false;
    }

    float target = mode->resting ? 0.0f : features->strongest_band_level;
    float speed_alpha = frame_dt / (MUSIC_SPEED_SMOOTH_SECONDS + frame_dt);
    mode->speed_level += speed_alpha * (target - mode->speed_level);

    // An onset must rise above both its recent baseline and the previous frame.
    // Sustained bass therefore does not repeatedly trigger full-red flashes.
    float bass = features->bass_rms;
    bool cooldown_over = !mode->have_bass_hit ||
        (uint32_t)(now_ms - mode->last_bass_ms) >= BASS_RETRIGGER_MS;
    if (!mode->resting && cooldown_over && bass >= BASS_MIN_RMS &&
        bass > mode->bass_baseline * BASS_TRIGGER_RATIO &&
        bass - mode->previous_bass >= BASS_MIN_RISE) {
        mode->red_level = 1.0f;
        mode->pulse_pending = true;
        mode->last_bass_ms = now_ms;
        mode->have_bass_hit = true;
    }
    float baseline_alpha = frame_dt / (BASS_BASELINE_SECONDS + frame_dt);
    mode->bass_baseline += baseline_alpha * (bass - mode->bass_baseline);
    mode->previous_bass = bass;
}

void music_mode_update(music_mode_t *mode, float dt_seconds, uint32_t now_ms)
{
    // Missing ADC frames must not leave strip 2 lit indefinitely.
    if (!mode->have_audio || (uint32_t)(now_ms - mode->last_audio_ms) >= AUDIO_STALE_MS) {
        mode->resting = true;
        mode->quiet_pending = false;
        mode->speed_level = 0.0f;
        mode->bass_baseline = 0.0f;
        mode->previous_bass = 0.0f;
    }
    if (mode->pulse_pending) {
        // Render at full brightness once before starting the fade.
        mode->pulse_pending = false;
    } else {
        mode->red_level = fmaxf(0.0f, mode->red_level - dt_seconds / BASS_FADE_SECONDS);
    }
    if (!mode->resting) {
        float level = fminf(1.0f, fmaxf(0.0f, mode->speed_level / MUSIC_FULL_SPEED_LEVEL));
        float speed = MUSIC_MIN_CYCLES_PER_SECOND + level *
            (MUSIC_MAX_CYCLES_PER_SECOND - MUSIC_MIN_CYCLES_PER_SECOND);
        mode->hue = fmodf(mode->hue + speed * dt_seconds, 1.0f);
    }
}
