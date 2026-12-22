#include <stdio.h>
#include <math.h>

#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/adc.h"
#include "config.h"
#include "audio_input.h"
#include "audio_analysis.h"
#include "music_mode.h"
#include "volume_bar.h"
#include "addressable.h"
#include "mode2_flavors.h"
#include "lcd1602.h"

typedef enum { MODE_RAINBOW, MODE_PULSE, MODE_ALTERNATE, MODE_OFF, MODE_ADC, MODE_COUNT } light_mode_t;
_Static_assert(STARTUP_MODE >= 0 && STARTUP_MODE < MODE_COUNT, "Invalid startup mode");
static light_mode_t current_mode;
static music_mode_t music;
static audio_features_t latest_audio;
static uint16_t audio_samples[AUDIO_FFT_SIZE];
static uint32_t analysis_us;
static volume_bar_t volume_bar;
static mode2_flavors_t flavors;
static uint16_t monitor_reading;
static uint32_t monitor_last_ms;
_Static_assert(ANALOG_MONITOR_PIN >= 26 && ANALOG_MONITOR_PIN <= 28,
               "Analog monitor requires an ADC GPIO");
_Static_assert(ANALOG_MONITOR_UPDATE_MS > 0, "Analog monitor refresh must be positive");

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
    // Traverse green -> cyan -> blue -> magenta, then return through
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

static const char *mode_name(light_mode_t mode)
{
    switch (mode) {
        case MODE_PULSE: return "2 bass + flavors";
        case MODE_ALTERNATE: return "3 alternating bass";
        case MODE_OFF: return "4 off";
        case MODE_ADC: return "5 analog reading";
        default: return "1 rainbow";
    }
}

static bool mode_uses_audio(light_mode_t mode)
{
    return mode == MODE_PULSE || mode == MODE_ALTERNATE;
}

static void update_display_status(void)
{
    static int shown_mode = -1;
    static uint32_t shown_flavor_changes;
    if (shown_mode == (int)current_mode &&
        (current_mode != MODE_PULSE || shown_flavor_changes == flavors.changes)) return;
    if (current_mode == MODE_ADC) lcd1602_set_adc(monitor_reading);
    else lcd1602_set_status((unsigned)current_mode + 1,
        current_mode == MODE_PULSE ? mode2_flavor_name(flavors.visual) : NULL,
        false);
    shown_mode = current_mode;
    shown_flavor_changes = flavors.changes;
}

static void select_mode(light_mode_t next)
{
    audio_input_stop();
    setBoth(0.0f, 0.0f, 0.0f);
    current_mode = next;
    if (mode_uses_audio(next)) music_mode_reset_blue(&music);
    else music_mode_reset(&music);
    latest_audio = (audio_features_t){0};
    analysis_us = 0;
    volume_bar_reset(&volume_bar);
    if (next == MODE_PULSE)
        mode2_flavors_reset(&flavors, to_ms_since_boot(get_absolute_time()), time_us_32());
    else if (next == MODE_ALTERNATE)
        mode2_flavors_reset_alternating(&flavors, to_ms_since_boot(get_absolute_time()));
    // The volume bar also runs in rainbow-only mode.
    if (next == MODE_ADC) {
        adc_init();
        adc_run(false);
        adc_gpio_init(ANALOG_MONITOR_PIN);
        adc_select_input(ANALOG_MONITOR_PIN - 26);
        adc_set_round_robin(0);
        adc_set_clkdiv(0);
        adc_fifo_setup(false, false, 1, false, false);
        adc_fifo_drain();
        (void)adc_read(); // Discard the first conversion after switching channels.
        monitor_reading = adc_read();
        monitor_last_ms = to_ms_since_boot(get_absolute_time());
    } else if (next != MODE_OFF) audio_input_start();
    update_display_status();
    printf("Mode: %s\n", mode_name(next));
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
    if (command == 'm' || command == '2') select_mode(MODE_PULSE);
    else if (command == 'r' || command == '1') select_mode(MODE_RAINBOW);
    else if (command == 'b' || command == '3') select_mode(MODE_ALTERNATE);
    else if (command == '4') select_mode(MODE_OFF);
    else if (command == '5') select_mode(MODE_ADC);
    else if (command == 'n') select_mode((current_mode + 1) % MODE_COUNT);
    else if (command == 'f' && current_mode == MODE_PULSE)
        mode2_flavors_change(&flavors, now_ms);
    else if (command == 's') {
        printf("mode=%s rms=%.4f bass=%.4f strongest=%.4f band=%u peak_hz=%.1f "
               "rest=%u rest_avg=%.4f song_avg=%.4f brightness=%.3f beat_band=%d beat_bands=%u fallback=%u "
               "bar=%.3f clipped=%u dropped=%lu analysis_us=%lu\n",
               mode_name(current_mode),
               (double)latest_audio.rms, (double)latest_audio.bass_rms,
               (double)latest_audio.strongest_band_level, latest_audio.strongest_band,
               (double)latest_audio.peak_hz, (unsigned)music.resting,
               (double)music.rest_average, (double)music.song_rms,
               (double)music.brightness, music.selected_beat_band, music.beat_band_limit,
               (unsigned)music.beat_fallback,
               (double)volume_bar.level,
               latest_audio.clipped_samples, (unsigned long)audio_input_dropped_frames(),
               (unsigned long)analysis_us);
        printf("lcd_ready=%u lcd_address=0x%02x\n", (unsigned)lcd1602_ready(), lcd1602_address());
        if (current_mode == MODE_ADC)
            printf("gp%u_raw=%u\n", (unsigned)ANALOG_MONITOR_PIN, (unsigned)monitor_reading);
        if (mode_uses_audio(current_mode)) {
            printf("flavor=%s visual=%s next_strip=%u age_ms=%lu pause_ms=%lu bass_rest=%u "
                   "rainbow_cps=%.4f purple_cycle_s=%.3f changes=%lu\n",
                   mode2_flavor_name(flavors.selected), mode2_flavor_name(flavors.visual),
                   flavors.next_strip2 ? 2u : 1u, (unsigned long)(now_ms - flavors.started_ms),
                   (unsigned long)mode2_flavors_pause_ms(&flavors, now_ms),
                   (unsigned)flavors.resting, (double)flavors.rainbow_speed,
                   (double)flavors.purple_period_seconds,
                   (unsigned long)flavors.changes);
        }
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
    addressable_init();
    lcd1602_init();
    select_mode(STARTUP_MODE);
    float hue = 0.0f;
    uint32_t last_update_ms = to_ms_since_boot(get_absolute_time());
    uint32_t last_bar_update_ms = last_update_ms;
    printf("USB commands: 1/r=rainbow, 2/m=flavors, 3/b=alternating bass, 4=off, 5=analog input, n=next, f=flavor, s=status\n");

    while (true) {
        uint32_t now_ms = to_ms_since_boot(get_absolute_time());
        poll_controls(now_ms);
        if (current_mode == MODE_ADC &&
            (uint32_t)(now_ms - monitor_last_ms) >= ANALOG_MONITOR_UPDATE_MS) {
            monitor_reading = adc_read();
            monitor_last_ms = now_ms;
            lcd1602_set_adc(monitor_reading);
        }
        uint32_t captured_ms;
        if (audio_input_read(audio_samples, &captured_ms)) {
            uint32_t started_us = time_us_32();
            if (mode_uses_audio(current_mode)) {
                audio_analyze(audio_samples, &latest_audio);
                bool had_beat = music.have_bass_hit;
                uint32_t previous_beat_ms = music.last_bass_ms;
                music_mode_audio(&music, &latest_audio, captured_ms);
                if (music.have_bass_hit &&
                    (!had_beat || music.last_bass_ms != previous_beat_ms))
                    mode2_flavors_beat(&flavors, captured_ms);
            } else {
                latest_audio = (audio_features_t){0};
                latest_audio.rms = audio_measure_rms(audio_samples);
            }
            volume_bar_audio(&volume_bar, latest_audio.rms, captured_ms);
            analysis_us = time_us_32() - started_us;
        }
        now_ms = to_ms_since_boot(get_absolute_time());
        if ((uint32_t)(now_ms - last_bar_update_ms) >= VOLUME_BAR_UPDATE_MS) {
            bar_pixel_t pixels[ADDRESSABLE_LED_COUNT] = {0};
            if (current_mode != MODE_OFF && current_mode != MODE_ADC)
                volume_bar_render(&volume_bar, now_ms, pixels);
            if (addressable_try_show(pixels)) {
                last_bar_update_ms = now_ms;
            }
        }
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
                case MODE_PULSE:
                case MODE_ALTERNATE: {
                    music_mode_update(&music, dt, now_ms);
                    bool fresh = music.have_audio &&
                        (uint32_t)(now_ms - music.last_audio_ms) < AUDIO_STALE_MS;
                    mode2_flavors_update(&flavors, now_ms, fresh);
                    flavor_rgb_t first, second;
                    mode2_flavors_render(&flavors, music.red_level, now_ms, &first, &second);
                    setRGB(first.r, first.g, first.b);
                    setRGB2(second.r, second.g, second.b);
                    break;
                }
                default: break;
            }
            update_display_status();
        }
        // Low priority, at most one bounded LCD transaction per iteration.
        lcd1602_service();
        tight_loop_contents();
    }
}
