#ifndef LIGHTS_CONFIG_H
#define LIGHTS_CONFIG_H

// GPIO numbers, not physical header pin numbers.
#define R1_PIN 18
#define G1_PIN 20
#define B1_PIN 19
#define R2_PIN 12
#define G2_PIN 11
#define B2_PIN 13
#define PWM_WRAP 65535

// MAX4466: VCC = 3.3 V, common GND, OUT = MIC_PIN.
// Exposed Pico ADC pins are GP26..GP28.
#define MIC_PIN 27
#ifndef TOUCH_PIN
#define TOUCH_PIN (22)         // Set to -1 to disable the touch input.
#endif
#define TOUCH_ACTIVE_HIGH 1
#define TOUCH_DEBOUNCE_MS 40u
#define MOTION_PIN (-1)        // Reserved; motion behavior is not implemented yet.
#define ADDRESSABLE_PIN (-1)   // Reserved until strip model/count are known.
#define OLED_SDA_PIN (-1)
#define OLED_SCL_PIN (-1)

#ifndef STARTUP_MODE
#define STARTUP_MODE 0         // 0 = original rainbow, 1 = music.
#endif
#define LIGHT_UPDATE_MS 10u
#define RAINBOW_CYCLES_PER_SECOND 0.1f
#define RAINBOW_RETURN_FRACTION 0.08f // Brief return through cool hues; skip red/yellow.

#define AUDIO_SAMPLE_RATE 16000u
#define AUDIO_FFT_SIZE 1024u   // Must be a power of two; one frame = 64 ms.
#define AUDIO_BASS_MIN_HZ 40.0f
#define AUDIO_BASS_MAX_HZ 250.0f
#define AUDIO_STALE_MS 250u

// Levels are relative to ADC half-range (2048), not calibrated decibels.
#define REST_ENTER_RMS 0.008f
#define REST_EXIT_RMS 0.012f
#define REST_HOLD_MS 120u
#define BASS_MIN_RMS 0.010f
#define BASS_TRIGGER_RATIO 1.6f
#define BASS_MIN_RISE 0.004f
#define BASS_BASELINE_SECONDS 0.5f
#define BASS_RETRIGGER_MS 150u
#define BASS_FADE_SECONDS 0.25f
#define MUSIC_MIN_CYCLES_PER_SECOND 0.03f
#define MUSIC_MAX_CYCLES_PER_SECOND 0.8f
#define MUSIC_FULL_SPEED_LEVEL 0.10f
#define MUSIC_SPEED_SMOOTH_SECONDS 0.12f

#endif
