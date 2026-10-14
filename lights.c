#include <stdio.h>
#include <math.h>

#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "config.h"
#include "audio_input.h"
#include "audio_analysis.h"
#include "music_mode.h"

typedef enum { MODE_RAINBOW, MODE_MUSIC, MODE_COUNT } light_mode_t;
_Static_assert(STARTUP_MODE >= 0 && STARTUP_MODE < MODE_COUNT, "Invalid startup mode");
static light_mode_t current_mode;
static music_mode_t music;
static audio_features_t latest_audio;
static uint16_t audio_samples[AUDIO_FFT_SIZE];
static uint32_t analysis_us;

typedef struct {
    float r;
    float g;
    float b;
} RGB;


// -------------------------
// PWM
// -------------------------

void init_pwm_pin(uint pin)
{
    gpio_set_function(pin, GPIO_FUNC_PWM);

    uint slice = pwm_gpio_to_slice_num(pin);

    pwm_set_wrap(slice, PWM_WRAP);
    pwm_set_enabled(slice, true);
}


void set_pwm_level(uint pin, float level)
{
    if (level < 0.0f)
        level = 0.0f;

    if (level > 1.0f)
        level = 1.0f;

    pwm_set_gpio_level(
        pin,
        (uint16_t)(level * PWM_WRAP)
    );
}


void setRGB(float red, float green, float blue)
{
    set_pwm_level(R1_PIN, red);
    set_pwm_level(G1_PIN, green);
    set_pwm_level(B1_PIN, blue);
}


void setRGB2(float red, float green, float blue)
{
    set_pwm_level(R2_PIN, red);
    set_pwm_level(G2_PIN, green);
    set_pwm_level(B2_PIN, blue);
}


void setBoth(float red, float green, float blue)
{
    setRGB(red, green, blue);
    setRGB2(red, green, blue);
}


// -------------------------
// HSV -> RGB
// -------------------------

RGB hsv_to_rgb(float h, float s, float v)
{
    RGB rgb;

    if (s == 0.0f) {
        rgb.r = v;
        rgb.g = v;
        rgb.b = v;
        return rgb;
    }

    // Keep hue between 0.0 and 1.0
    h = fmodf(h, 1.0f);

    if (h < 0.0f)
        h += 1.0f;

    float scaled = h * 6.0f;

    int i = (int)scaled;
    float f = scaled - i;

    float p = v * (1.0f - s);
    float q = v * (1.0f - s * f);
    float t = v * (1.0f - s * (1.0f - f));

    switch (i % 6) {

        case 0:
            rgb.r = v;
            rgb.g = t;
            rgb.b = p;
            break;

        case 1:
            rgb.r = q;
            rgb.g = v;
            rgb.b = p;
            break;

        case 2:
            rgb.r = p;
            rgb.g = v;
            rgb.b = t;
            break;

        case 3:
            rgb.r = p;
            rgb.g = q;
            rgb.b = v;
            break;

        case 4:
            rgb.r = t;
            rgb.g = p;
            rgb.b = v;
            break;

        default:
            rgb.r = v;
            rgb.g = p;
            rgb.b = q;
            break;
    }

    return rgb;
}

static RGB rainbow_rgb(float phase, float value)
{
    // Traverse green -> cyan -> blue -> magenta, then return quickly through
    // the same cool hues rather than displaying the red/orange/yellow arc.
    // Both ends meet continuously, including at the phase wrap.
    float sweep_fraction = 1.0f - RAINBOW_RETURN_FRACTION;
    float progress = phase < sweep_fraction ? phase / sweep_fraction :
        (1.0f - phase) / RAINBOW_RETURN_FRACTION;
    float hue = 1.0f / 3.0f + progress * 0.5f;
    return hsv_to_rgb(hue, 1.0f, value);
}

_Static_assert(RAINBOW_RETURN_FRACTION > 0.0f && RAINBOW_RETURN_FRACTION < 1.0f,
               "Rainbow return fraction must be between zero and one");


// -------------------------
// Main
// -------------------------

static void select_mode(light_mode_t next)
{
    audio_input_stop();
    setBoth(0.0f, 0.0f, 0.0f);
    current_mode = next;
    music_mode_reset(&music);
    latest_audio = (audio_features_t){0};
    analysis_us = 0;
    if (next == MODE_MUSIC) audio_input_start();
    printf("Mode: %s\n", next == MODE_MUSIC ? "music" : "rainbow");
}

static void poll_controls(uint32_t now_ms)
{
#if TOUCH_PIN >= 0
    static bool raw_previous, stable;
    static uint32_t changed_ms;
    bool pressed = gpio_get(TOUCH_PIN) == TOUCH_ACTIVE_HIGH;
    if (pressed != raw_previous) {
        raw_previous = pressed;
        changed_ms = now_ms;
    }
    if (pressed != stable && (uint32_t)(now_ms - changed_ms) >= TOUCH_DEBOUNCE_MS) {
        stable = pressed;
        if (stable) select_mode((current_mode + 1) % MODE_COUNT);
    }
#else
    (void)now_ms;
#endif
    // USB serial control until the capacitive sensor pin is configured.
    int command = getchar_timeout_us(0);
    if (command == 'm') select_mode(MODE_MUSIC);
    else if (command == 'r') select_mode(MODE_RAINBOW);
    else if (command == 'n') select_mode((current_mode + 1) % MODE_COUNT);
    else if (command == 's') {
        printf("mode=%s rms=%.4f bass=%.4f strongest=%.4f band=%u peak_hz=%.1f "
               "rest=%u clipped=%u dropped=%lu analysis_us=%lu\n",
               current_mode == MODE_MUSIC ? "music" : "rainbow",
               (double)latest_audio.rms, (double)latest_audio.bass_rms,
               (double)latest_audio.strongest_band_level, latest_audio.strongest_band,
               (double)latest_audio.peak_hz, (unsigned)music.resting,
               latest_audio.clipped_samples, (unsigned long)audio_input_dropped_frames(),
               (unsigned long)analysis_us);
    }
}

int main(void)
{
    stdio_init_all();

    init_pwm_pin(R1_PIN);
    init_pwm_pin(G1_PIN);
    init_pwm_pin(B1_PIN);

    init_pwm_pin(R2_PIN);
    init_pwm_pin(G2_PIN);
    init_pwm_pin(B2_PIN);

#if TOUCH_PIN >= 0
    gpio_init(TOUCH_PIN);
    gpio_set_dir(TOUCH_PIN, GPIO_IN);
    if (TOUCH_ACTIVE_HIGH) gpio_pull_down(TOUCH_PIN);
    else gpio_pull_up(TOUCH_PIN);
#endif
    audio_analysis_init();
    select_mode(STARTUP_MODE);
    float hue = 0.0f;
    uint32_t last_update_ms = to_ms_since_boot(get_absolute_time());
    printf("USB commands: r=rainbow, m=music, n=next, s=audio status\n");

    while (true) {
        uint32_t now_ms = to_ms_since_boot(get_absolute_time());
        poll_controls(now_ms);
        uint32_t captured_ms;
        if (current_mode == MODE_MUSIC && audio_input_read(audio_samples, &captured_ms)) {
            uint32_t started_us = time_us_32();
            audio_analyze(audio_samples, &latest_audio);
            analysis_us = time_us_32() - started_us;
            music_mode_audio(&music, &latest_audio, captured_ms);
        }
        now_ms = to_ms_since_boot(get_absolute_time());
        uint32_t elapsed_ms = now_ms - last_update_ms;
        if (elapsed_ms >= LIGHT_UPDATE_MS) {
            float dt = (float)elapsed_ms / 1000.0f;
            last_update_ms = now_ms;
            switch (current_mode) {
                case MODE_RAINBOW: {
                    hue = fmodf(hue + RAINBOW_CYCLES_PER_SECOND * dt, 1.0f);
                    RGB rgb = rainbow_rgb(hue, 1.0f);
                    setBoth(rgb.r, rgb.g, rgb.b);
                    break;
                }
                case MODE_MUSIC: {
                    music_mode_update(&music, dt, now_ms);
                    setRGB(music.red_level, 0.0f, 0.0f);
                    RGB rgb = rainbow_rgb(music.hue, music.resting ? 0.0f : 1.0f);
                    setRGB2(rgb.r, rgb.g, rgb.b);
                    break;
                }
                default: break;
            }
        }
        tight_loop_contents();
    }
}
