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
#define ANALOG_MONITOR_PIN 26 // GP26 / ADC0, physical pin 31; testing GP28 replacement.
#define ANALOG_MONITOR_UPDATE_MS 100u // Mode 5 LCD refresh, 10 readings/second.
#ifndef TOUCH_PIN
#define TOUCH_PIN (22)         // Set to -1 to disable the touch input.
#endif
#define TOUCH_ACTIVE_HIGH 1
#define TOUCH_DEBOUNCE_MS 40u
#define MOTION_PIN (-1)        // Reserved; motion behavior is not implemented yet.
#define ADDRESSABLE_PIN 15
#define ADDRESSABLE_LED_COUNT 8u
#define ADDRESSABLE_RGBW 0          // Set to 1 for a 32-bit RGBW strip (white stays off).
#define ADDRESSABLE_GRB 1           // Common NeoPixel order; set to 0 for RGB.
#define VOLUME_BAR_REVERSED 0       // LED 0 is the bottom; set to 1 to reverse.
#define VOLUME_BAR_GREEN_LEDS 4u
#define VOLUME_BAR_YELLOW_LEDS 2u   // Remaining LEDs are red.
#define VOLUME_BAR_BRIGHTNESS 0.15f
#define VOLUME_BAR_FLOOR_RMS 0.008f
#define VOLUME_BAR_FULL_RMS 0.20f   // Tune to microphone gain / desired room volume.
#define VOLUME_BAR_ATTACK_SECONDS 0.0f  // 0 = immediate; increase for smoother rises.
#define VOLUME_BAR_RELEASE_SECONDS 0.0f // 0 = immediate; increase for slower falls.
#define VOLUME_BAR_UPDATE_HZ 10u        // Display updates/second; fresh audio arrives ~15.6 Hz.
#define VOLUME_BAR_UPDATE_MS ((1000u + VOLUME_BAR_UPDATE_HZ - 1u) / VOLUME_BAR_UPDATE_HZ)
#define DISPLAY_SDA_PIN 4           // I2C0 SDA, physical Pico pin 6.
#define DISPLAY_SCL_PIN 5           // I2C0 SCL, physical Pico pin 7.
#define LCD_ENABLED 1
#define LCD_I2C_ADDRESS 0           // 0 = try common backpack addresses 0x27 and 0x3f.
#define LCD_I2C_HZ 100000u          // PCF8574 standard-mode limit.
#define LCD_I2C_TIMEOUT_US 1500u
#define LCD_RETRY_MS 2000u
#define LCD_HEALTH_CHECK_MS 500u    // Detect a missing or power-cycled backpack.
#define LCD_RS_MASK 0x01u
#define LCD_ENABLE_MASK 0x04u
#define LCD_BACKLIGHT_MASK 0x08u
// Common backpack: P0=RS, P1=RW (held low), P2=E, P3=backlight, P4..7=D4..7.

#ifndef STARTUP_MODE
#define STARTUP_MODE 0         // 0 rainbow, 1 flavors, 2 alternating bass, 3 off, 4 ADC monitor.
#endif
#define LIGHT_UPDATE_MS 10u
#define RAINBOW_CYCLES_PER_SECOND 0.05f // 10 seconds each way; no faster forward sweep.
#define RAINBOW_RETURN_FRACTION 0.5f // Equal time/speed in both directions.

#define AUDIO_SAMPLE_RATE 16000u
#define AUDIO_FFT_SIZE 1024u   // Must be a power of two; one frame = 64 ms.
#define AUDIO_BASS_MIN_HZ 40.0f
#define AUDIO_BASS_MAX_HZ 250.0f
#define AUDIO_STALE_MS 250u
#define REST_MIN_HZ 40.0f
#define REST_MAX_HZ 3000.0f          // Exclude very high frequencies from rest detection.
#define REST_AVERAGE_FRAMES 3u      // Moving average of spectral power (~192 ms).

// Levels are relative to ADC half-range (2048), not calibrated decibels.
#define REST_ENTER_RMS 0.008f
#define REST_EXIT_RMS 0.012f
#define REST_HOLD_MS 120u
#define REST_DROP_RATIO 0.45f        // Averaged level drops to 45% of its recent reference.
#define REST_RECOVERY_RATIO 0.65f    // Sound has returned at 65% of the pre-drop level.
#define REST_BASELINE_SECONDS 1.5f
#define REST_TIMEOUT_MS 2000u       // Resume after 2 seconds even if volume stays low.
#define SONG_AVERAGE_SECONDS 3.0f   // Running average of active, filtered audio power.
#define BLUE_SONG_AVERAGE_SECONDS 30.0f // Blue-volume profile's room reference.
#define BLUE_SONG_RELEARN_MS 30000u // Do not bypass the long average after a short quiet passage.
#define SONG_GATE_POWER_RATIO 0.10f // Ignore levels >10 dB below reference while learning.
#define SONG_RELEARN_MS 5000u       // Adopt a sustained quieter playback level.
#define MUSIC_BRIGHTNESS_ATTACK_SECONDS 0.04f
#define MUSIC_BRIGHTNESS_RELEASE_SECONDS 0.12f
#define BLUE_BRIGHTNESS_AT_AVERAGE 0.75f
#define BLUE_VOLUME_CONTRAST 1.0f   // Above-average response: 1.5x average reaches full brightness.
#define BLUE_RELEASE_SECONDS 0.60f // Modes 2/3 blue: full-scale fade down, instant rise.
#define MODE2_BASS_FADE_SECONDS 0.35f // Preserved previous mode 3 pulse setting.
#ifndef MODE2_FLAVOR_MIN_MS
#define MODE2_FLAVOR_MIN_MS 5000u
#endif
#ifndef MODE2_FLAVOR_MAX_MS
#define MODE2_FLAVOR_MAX_MS 10000u
#endif
#ifndef MODE2_FLAVOR_PAUSE_START_MS
#define MODE2_FLAVOR_PAUSE_START_MS 4000u
#endif
#ifndef MODE2_FLAVOR_PAUSE_END_MS
#define MODE2_FLAVOR_PAUSE_END_MS 0u
#endif
#define MODE2_SOLID_BLUE_LEVEL 0.75f
#define MODE2_RAINBOW_LEVEL 0.75f
#define MODE2_RAINBOW_MIN_SPEED 0.15f // Cycles/second, chosen once per selection.
#define MODE2_RAINBOW_MAX_SPEED 0.52f
#define MODE2_PURPLE_MIN_LEVEL 0.0f
#define MODE2_PURPLE_MAX_LEVEL 0.20f
#define MODE2_PURPLE_PERIOD_SECONDS 8.0f // Fallback until pulse spacing is available.
#define MODE2_PURPLE_PULSES_PER_CYCLE 10.0f
#define MODE3_BASS_HIT_ADD 0.25f     // Add this much brightness per detected hit, cap at 1.
#define MODE3_BASS_DECAY_FLAT 0.10f  // Brightness units removed per second.
#define MODE3_BASS_DECAY_FRACTION 0.25f // Additional fraction of CURRENT brightness per second.
#define BASS_MIN_RMS 0.003f          // Safety floor; per-band sensitivity adapts above this.
#define BASS_TRIGGER_RATIO 1.6f
#define BASS_MIN_RISE 0.0005f
#define BEAT_RISE_RATIO 0.35f
#define BEAT_NOISE_MULTIPLIER 1.5f
#define BEAT_FALLBACK_MS 5000u      // Raise the beat cap one band per 5 s without a pulse.
#define BEAT_MIN_INTERVAL_MS 180u
#define BEAT_MAX_INTERVAL_MS 1800u
#define BEAT_INTERVAL_TOLERANCE 0.35f
#define BEAT_CONSISTENT_HITS 3u
#define BASS_BASELINE_SECONDS 0.5f
#define BASS_RETRIGGER_MS 150u
#define BASS_FADE_SECONDS 0.25f
#define MUSIC_MIN_CYCLES_PER_SECOND 0.015f
#define MUSIC_MAX_CYCLES_PER_SECOND 0.4f
#define MUSIC_FULL_SPEED_LEVEL 0.10f
#define MUSIC_SPEED_SMOOTH_SECONDS 0.12f

#endif
