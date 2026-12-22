#include "music_mode.h"
#include "config.h"
#include <math.h>
#include <string.h>

void music_mode_reset(music_mode_t *mode)
{
    memset(mode, 0, sizeof(*mode));
    mode->resting = true;
    mode->selected_beat_band = -1;
    mode->beat_band_limit = 3;
}

void music_mode_reset_blue(music_mode_t *mode)
{
    music_mode_reset(mode);
    mode->blue_mode = true;
}

void music_mode_reset_additive(music_mode_t *mode)
{
    music_mode_reset_blue(mode);
    mode->additive_bass = true;
}

_Static_assert(MODE3_BASS_HIT_ADD > 0.0f && MODE3_BASS_HIT_ADD <= 1.0f,
               "Additive hit amount must be in (0, 1]");
_Static_assert(MODE3_BASS_DECAY_FLAT > 0.0f && MODE3_BASS_DECAY_FRACTION >= 0.0f,
               "Additive decay requires a positive flat rate and nonnegative fraction");

_Static_assert(REST_AVERAGE_FRAMES > 0, "Rest averaging needs at least one frame");

static float average_rest(music_mode_t *mode, float rms)
{
    mode->rest_power_sum -= mode->rest_power[mode->rest_index];
    mode->rest_power[mode->rest_index] = rms * rms;
    mode->rest_power_sum += rms * rms;
    mode->rest_index = (mode->rest_index + 1) % REST_AVERAGE_FRAMES;
    if (mode->rest_count < REST_AVERAGE_FRAMES) ++mode->rest_count;
    mode->rest_average = sqrtf(fmaxf(0.0f, mode->rest_power_sum / mode->rest_count));
    return mode->rest_average;
}

static void detect_beat(music_mode_t *mode, const audio_features_t *features,
                        float dt, uint32_t now_ms)
{
    bool onset[AUDIO_BEAT_BANDS] = {false};
    float alpha = dt / (BASS_BASELINE_SECONDS + dt);
    for (unsigned i = 0; i < AUDIO_BEAT_BANDS; ++i) {
        beat_band_t *band = &mode->beat[i];
        float level = features->beat_rms[i];
        float background = fmaxf(band->baseline * BASS_TRIGGER_RATIO,
            band->baseline + BEAT_NOISE_MULTIPLIER * band->deviation);
        // A brief gap in a strong sustained note must still permit its next
        // attack; compare the recent background OR the preceding quiet frame.
        float threshold = fmaxf(BASS_MIN_RMS,
            fminf(background, band->previous * BASS_TRIGGER_RATIO));
        float rise = fmaxf(BASS_MIN_RISE, fmaxf(band->baseline * BEAT_RISE_RATIO,
            band->deviation * BEAT_RISE_RATIO));
        uint32_t interval = now_ms - band->last_onset_ms;
        bool cooldown = !band->have_onset || interval >= BASS_RETRIGGER_MS;
        if (cooldown && level > threshold && level - band->previous >= rise) {
            onset[i] = true;
            bool valid = band->have_onset && interval >= BEAT_MIN_INTERVAL_MS &&
                         interval <= BEAT_MAX_INTERVAL_MS;
            bool matches = valid && (band->consistent_hits == 1 ||
                fabsf((float)interval - band->interval_ms) <=
                band->interval_ms * BEAT_INTERVAL_TOLERANCE);
            if (matches) {
                if (band->consistent_hits < BEAT_CONSISTENT_HITS) ++band->consistent_hits;
                band->interval_ms = band->interval_ms == 0 ? (float)interval :
                    band->interval_ms + 0.25f * ((float)interval - band->interval_ms);
            } else {
                band->consistent_hits = 1;
                band->interval_ms = 0;
            }
            band->last_onset_ms = now_ms;
            band->have_onset = true;
        }
        band->deviation += alpha * (fabsf(level - band->baseline) - band->deviation);
        band->baseline += alpha * (level - band->baseline);
        band->previous = level;
    }

    // Open only one additional band after each full interval without a pulse.
    // A high-frequency candidate cannot bypass the current cap, even if its
    // timing is consistent. All bands still learn in the background.
    if ((uint32_t)(now_ms - mode->beat_search_step_ms) >= BEAT_FALLBACK_MS &&
        mode->beat_band_limit < AUDIO_BEAT_BANDS) {
        ++mode->beat_band_limit;
        mode->beat_search_step_ms = now_ms;
    }
    unsigned limit = mode->beat_band_limit;
    int selected = -1;
    for (unsigned i = 0; i < limit; ++i) {
        if (mode->beat[i].consistent_hits >= BEAT_CONSISTENT_HITS &&
            (uint32_t)(now_ms - mode->beat[i].last_onset_ms) <= BEAT_MAX_INTERVAL_MS) {
            selected = (int)i;
            break;
        }
    }
    // Preserve immediate bass response while accumulating consistency evidence;
    // once a repeatable rhythm is found, isolated hits in other bands lose priority.
    if (selected < 0) {
        for (unsigned i = 0; i < limit; ++i) {
            if (onset[i]) { selected = (int)i; break; }
        }
    }
    if (selected >= 0) mode->selected_beat_band = selected;
    bool cooldown = !mode->have_bass_hit ||
        (uint32_t)(now_ms - mode->last_bass_ms) >= BASS_RETRIGGER_MS;
    if (selected >= 0 && onset[selected] && cooldown) {
        mode->red_level = mode->additive_bass ?
            fminf(1.0f, mode->red_level + MODE3_BASS_HIT_ADD) : 1.0f;
        mode->pulse_pending = true;
        mode->last_bass_ms = now_ms;
        mode->have_bass_hit = true;
        mode->beat_search_step_ms = now_ms;
        // Return to bass-only as soon as a bass attack is selected again.
        if (selected < 3) mode->beat_band_limit = 3;
    }
    mode->beat_fallback = mode->beat_band_limit > 3;
}

static void start_rest(music_mode_t *mode, float resume_rms, uint32_t now_ms)
{
    mode->resting = true;
    mode->timed_rest = true;
    mode->rest_started_ms = now_ms;
    mode->rest_resume_rms = fmaxf(REST_EXIT_RMS, resume_rms);
    mode->quiet_pending = false;
}

static void update_song_level(music_mode_t *mode, float rms, float dt, uint32_t now_ms)
{
    float power = rms * rms;
    // Reuse 40 Hz..3 kHz audio. Quiet/rest frames must not drag the
    // normal-song reference down and gradually make background noise full bright.
    bool active = (mode->blue_mode || !mode->resting) && rms >= REST_EXIT_RMS;
    if (!active) {
        mode->quieter_pending = false;
    } else if (!mode->have_song_reference) {
        mode->song_power = power;
        mode->have_song_reference = true;
    } else if (power >= mode->song_power * SONG_GATE_POWER_RATIO) {
        float seconds = mode->blue_mode ? BLUE_SONG_AVERAGE_SECONDS : SONG_AVERAGE_SECONDS;
        float alpha = dt / (seconds + dt);
        mode->song_power += alpha * (power - mode->song_power);
        mode->quieter_pending = false;
    } else {
        // A genuinely quieter track/volume setting must eventually establish
        // a new reference after the rest timeout, rather than staying dim forever.
        if (!mode->quieter_pending) {
            mode->quieter_pending = true;
            mode->quieter_since_ms = now_ms;
        } else if ((uint32_t)(now_ms - mode->quieter_since_ms) >=
                   (mode->blue_mode ? BLUE_SONG_RELEARN_MS : SONG_RELEARN_MS)) {
            mode->song_power = power;
            mode->quieter_pending = false;
        }
    }
    mode->song_rms = mode->have_song_reference ? sqrtf(mode->song_power) : 0.0f;
    // Remove the configured quiet floor before scaling brightness, so a quiet
    // room cannot remain faintly lit just because a rest timeout has expired.
    float signal = fmaxf(0.0f, rms - REST_ENTER_RMS);
    float reference = fmaxf(REST_EXIT_RMS - REST_ENTER_RMS,
                            mode->song_rms - REST_ENTER_RMS);
    if (mode->blue_mode) {
        // Keep 50% at the room reference, but make above-average sounds
        // brighter sooner. Quiet passages retain proportional dimming.
        float ratio = mode->have_song_reference ? rms / mode->song_rms : 0.0f;
        float level = ratio <= 1.0f ? BLUE_BRIGHTNESS_AT_AVERAGE * ratio :
            BLUE_BRIGHTNESS_AT_AVERAGE + BLUE_VOLUME_CONTRAST * (ratio - 1.0f);
        mode->brightness_target = !mode->have_song_reference || rms <= REST_ENTER_RMS ? 0.0f :
            fminf(1.0f, fmaxf(0.0f, level));
    } else {
        mode->brightness_target = mode->resting || !mode->have_song_reference ? 0.0f :
            fminf(1.0f, signal / reference);
    }
}

void music_mode_audio(music_mode_t *mode, const audio_features_t *features, uint32_t now_ms)
{
    float frame_dt = (float)AUDIO_FFT_SIZE / AUDIO_SAMPLE_RATE;
    bool first_frame = !mode->have_audio;
    if (first_frame) {
        mode->audio_started_ms = now_ms;
        mode->beat_search_step_ms = now_ms;
        mode->beat_band_limit = 3;
    }
    if (mode->have_audio) {
        frame_dt = (float)(uint32_t)(now_ms - mode->last_audio_ms) / 1000.0f;
    }
    mode->last_audio_ms = now_ms;
    mode->have_audio = true;

    float rms = average_rest(mode, features->rest_rms);
    if (first_frame) mode->rms_baseline = rms;
    if (mode->resting) {
        float resume_rms = mode->timed_rest ? mode->rest_resume_rms : REST_EXIT_RMS;
        if (rms >= resume_rms) {
            mode->resting = false;
            mode->timed_rest = false;
            mode->quiet_pending = false;
            mode->quiet_suppressed = false;
            mode->rms_baseline = rms;
        }
    } else {
        // Compare averaged, frequency-limited power against a recent average,
        // not individual frame peaks or high-frequency hiss/cymbals.
        bool sudden_drop = !first_frame && mode->rms_baseline >= REST_EXIT_RMS &&
            rms <= mode->rms_baseline * REST_DROP_RATIO;
        if (sudden_drop) {
            float before_drop = mode->rms_baseline;
            start_rest(mode, before_drop * REST_RECOVERY_RATIO, now_ms);
        } else {
            if (rms >= REST_EXIT_RMS) {
                if (mode->quiet_suppressed) mode->rms_baseline = rms;
                mode->quiet_suppressed = false;
            }
            if (rms < REST_ENTER_RMS && !mode->quiet_suppressed) {
                if (!mode->quiet_pending) {
                    mode->quiet_pending = true;
                    mode->quiet_since_ms = now_ms;
                } else if ((uint32_t)(now_ms - mode->quiet_since_ms) >= REST_HOLD_MS) {
                    start_rest(mode, REST_EXIT_RMS, now_ms);
                }
            } else {
                mode->quiet_pending = false;
            }
        }
    }
    float rms_alpha = frame_dt / (REST_BASELINE_SECONDS + frame_dt);
    mode->rms_baseline += rms_alpha * (rms - mode->rms_baseline);
    mode->previous_rms = rms;
    // Blue uses the latest frequency-limited frame instead of the three-frame
    // rest average. Its room reference remains slow, while the output reacts now.
    update_song_level(mode, mode->blue_mode ? features->rest_rms : rms, frame_dt, now_ms);
    if (mode->blue_mode && mode->brightness_target > mode->brightness)
        mode->brightness = mode->brightness_target;

    float target = mode->resting ? 0.0f : features->strongest_band_level;
    float speed_alpha = frame_dt / (MUSIC_SPEED_SMOOTH_SECONDS + frame_dt);
    mode->speed_level += speed_alpha * (target - mode->speed_level);

    // Strip 1 detection is independent of strip 2's filtered rest state, so
    // high-frequency fallback can work even when the rainbow is resting.
    detect_beat(mode, features, frame_dt, now_ms);
}

void music_mode_update(music_mode_t *mode, float dt_seconds, uint32_t now_ms)
{
    // Missing ADC frames must not leave strip 2 lit indefinitely.
    if (!mode->have_audio || (uint32_t)(now_ms - mode->last_audio_ms) >= AUDIO_STALE_MS) {
        mode->resting = true;
        mode->timed_rest = false;
        mode->quiet_pending = false;
        mode->speed_level = 0.0f;
        memset(mode->beat, 0, sizeof(mode->beat));
        memset(mode->rest_power, 0, sizeof(mode->rest_power));
        mode->rest_power_sum = 0;
        mode->rest_index = mode->rest_count = 0;
        mode->rest_average = 0;
        mode->have_audio = false;
        mode->have_bass_hit = false;
        mode->selected_beat_band = -1;
        mode->beat_band_limit = 3;
        mode->beat_fallback = false;
        mode->rms_baseline = 0.0f;
        mode->previous_rms = 0.0f;
        mode->song_power = mode->song_rms = 0.0f;
        mode->brightness = mode->brightness_target = 0.0f;
        mode->have_song_reference = false;
        mode->quieter_pending = false;
    } else if (mode->resting && mode->timed_rest &&
               (uint32_t)(now_ms - mode->rest_started_ms) >= REST_TIMEOUT_MS) {
        // Timeout resumes the rainbow even in continued quiet. Rebase the
        // detector and suppress another absolute-silence rest until sound
        // returns; otherwise the same quiet passage would immediately blank it.
        mode->resting = false;
        mode->timed_rest = false;
        mode->quiet_pending = false;
        mode->quiet_suppressed = true;
        mode->rms_baseline = mode->previous_rms;
    }
    if (mode->blue_mode) {
        // Instant attack, limited downward slew. Never fade below the latest
        // loudness target; quiet audio fades out instead of flashing off.
        mode->brightness = mode->brightness_target >= mode->brightness ?
            mode->brightness_target :
            fmaxf(mode->brightness_target, mode->brightness - dt_seconds / BLUE_RELEASE_SECONDS);
    } else if (mode->resting) {
        mode->brightness = 0.0f;
    } else {
        float difference = mode->brightness_target - mode->brightness;
        float seconds = difference >= 0.0f ? MUSIC_BRIGHTNESS_ATTACK_SECONDS :
                                             MUSIC_BRIGHTNESS_RELEASE_SECONDS;
        float step = dt_seconds / seconds;
        mode->brightness += fminf(step, fmaxf(-step, difference));
    }
    if (mode->pulse_pending) {
        // Render the hit's new level once before starting the fade.
        mode->pulse_pending = false;
    } else {
        float decrease;
        if (mode->additive_bass) {
            float rate = MODE3_BASS_DECAY_FLAT + MODE3_BASS_DECAY_FRACTION * mode->red_level;
            decrease = dt_seconds * rate;
        } else {
            float fade_seconds = mode->blue_mode ? MODE2_BASS_FADE_SECONDS : BASS_FADE_SECONDS;
            decrease = dt_seconds / fade_seconds;
        }
        mode->red_level = fmaxf(0.0f, mode->red_level - decrease);
    }
    if (!mode->resting && !mode->blue_mode) {
        float level = fminf(1.0f, fmaxf(0.0f, mode->speed_level / MUSIC_FULL_SPEED_LEVEL));
        float speed = MUSIC_MIN_CYCLES_PER_SECOND + level *
            (MUSIC_MAX_CYCLES_PER_SECOND - MUSIC_MIN_CYCLES_PER_SECOND);
        mode->hue = fmodf(mode->hue + speed * dt_seconds, 1.0f);
    }
}
