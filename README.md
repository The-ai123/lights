# Pico RGB lights

Five modes are available in the main firmware:

- **Rainbow (startup default):** both strips share a smooth rainbow, taking 10 seconds in each direction.
- **Mode 2 — Bass + flavors:** selects solid blue, rainbow, dim purple fade, or rainbow pulse. The first three keep strip 1's normal red bass pulses; rainbow pulse makes strip 1 a steady smooth rainbow and strip 2 flash a new rainbow color on each bass hit.
- **Mode 3 — Alternating bass:** successive detected bass hits trigger red pulses on strip 1, then strip 2, repeating. Each fades independently using `MODE2_BASS_FADE_SECONDS`, allowing overlapping fades. Starts dark with the next hit assigned to strip 1. Stays in this behavior until the mode changes, with no automatic flavor changes.
- **Mode 4 — Off:** all three LED strips are off, microphone capture stops, and the LCD remains available with MODE 4 OFF. Returning to modes 1–3 restarts normal capture.
- **Mode 5 — GP26 analog monitor:** displays the latest 12-bit raw ADC reading as `26:1234` (range 0–4095) in the first seven LCD cells. Samples GP26 / ADC0 every `ANALOG_MONITOR_UPDATE_MS` (100 ms, 10 Hz). All LED strips stay off. Microphone DMA is stopped before using the shared ADC; switching back to modes 1–3 restores the microphone channel, FIFO/DMA and sampling rate. USB `s` includes `gp26_raw`.

Dim purple uses the mean spacing across the last five detected bass pulse timestamps (four intervals), with a complete fade-out/fade-in cycle every `MODE2_PURPLE_PULSES_PER_CYCLE` (10) estimated pulses. For example, 500 ms spacing gives a five-second cycle. Purple fades between off and 20% brightness. Updates preserve the current fade phase; long gaps beyond `BEAT_MAX_INTERVAL_MS` are excluded from the timing window. Until an interval is available it uses the eight-second fallback, and during rests it keeps the last estimate. Tracking uses fixed memory and reuses the existing beat detector.



## Mode 2 flavors

Flavor means a strip changing behavior within the same mode. Mode 2 starts with solid blue and randomly selects a different flavor after a qualifying bass pause ends. It uses **the exact detected hits that trigger strip 1**, not a separate loudness/rest classifier.

- `MODE2_FLAVOR_MIN_MS` is currently user-configured to 500 ms (original default 30 seconds): no automatic change during that interval.
- The required beat-free pause decreases from the current `MODE2_FLAVOR_PAUSE_START_MS` (4 seconds) to `MODE2_FLAVOR_PAUSE_END_MS` (100 ms) at the maximum age.
- Selection occurs on the **next detected hit after that pause** (falling edge of the rest). Remaining silent does not change flavor early.
- `MODE2_FLAVOR_MAX_MS` is currently user-configured to 10 seconds (original default three minutes): force a new choice at that age.
- Capture loss clears the pause baseline rather than counting as a musical rest.

| Flavor | Companion behavior |
| --- | --- |
| Solid blue | Constant `MODE2_SOLID_BLUE_LEVEL` (0.75). |
| Rainbow | Cool-hue rainbow; choose a speed once between `MODE2_RAINBOW_MIN_SPEED` and `MODE2_RAINBOW_MAX_SPEED` (0.015–0.12 cycles/second), then keep it fixed. |
| Dim purple fade | Smooth fade between off and 20%; full cycle spans 10 pulses at the estimated recent bass rate. |
| Rainbow pulse | Strip 1 runs a smooth cool rainbow at a random fixed speed chosen on entry. Every bass hit flashes strip 2 in a different green/cyan/blue/magenta color; each pulse retains its color while fading with `MODE2_BASS_FADE_SECONDS`. Strip 2 starts dark and goes dark between separated hits; strip 1 keeps its rainbow running. |

No consecutive choices repeat. Both RGB outputs render every 10 ms. Strip 0 and mode 3 remain independent; no extra FFT or sampling buffer is added.

USB `f` manually skips flavor in mode 2, bypassing the automatic lockout. `s` reports flavor, next alternating strip, age, pause threshold, bass-rest state, rainbow speed, and change count.

## Strip 0 — eight-LED volume bar

The addressable strip on **GP15** is a microphone volume meter in **modes 1–3**, and is dark in off mode. It fills from LED 0 (bottom) upward: four green LEDs, two yellow, then two red. It uses full-spectrum, DC-removed microphone RMS without extra attack/release smoothing by default, for a sharp, flickery response.

The user confirmed the unlabeled strip works with the configured **WS2812/NeoPixel-compatible, 800 kHz, 24-bit GRB** driver. `ADDRESSABLE_GRB` switches GRB/RGB order; `ADDRESSABLE_RGBW` enables 32-bit RGBW with white kept off. `VOLUME_BAR_REVERSED` swaps physical fill direction.

`VOLUME_BAR_FLOOR_RMS` and `VOLUME_BAR_FULL_RMS` set the microphone levels for empty/full; full defaults to 0.20 relative RMS. `VOLUME_BAR_BRIGHTNESS` defaults to 15% pixel drive. Tune the full-scale level for microphone gain and room loudness. The display clears if microphone frames stop arriving.

Set `VOLUME_BAR_UPDATE_HZ` in `config.h` to change display updates per second (default **10**, one update every 100 ms). `VOLUME_BAR_ATTACK_SECONDS` and `VOLUME_BAR_RELEASE_SECONDS` default to zero for immediate level changes; increase them to smooth rises or falls. The old display refresh was already faster, but smoothing softened its response; the new settings remove that lag. Fresh microphone levels arrive about 15.6 times per second, so faster display rates repeat some audio readings.

PIO sends the entire preloaded eight-pixel frame without blocking, disabling interrupts, or claiming another DMA channel. In rainbow-only mode the microphone runs but only RMS is calculated, avoiding an unnecessary FFT. The display is a relative level meter, not calibrated sound pressure.

Mode 1's rainbow skips red, orange, and yellow: green → cyan → blue → magenta, then back at the same pace. Each direction takes half a cycle (`RAINBOW_RETURN_FRACTION = 0.5`). Modes 2/3 use fixed blue instead of an audio rainbow.

## Wiring and mode selection

### 1602A character LCD

The display was initially called an OLED; the user confirmed a two-row character display with a contrast adjustment and parallel-to-I2C backpack. Firmware now targets a **16x2 HD44780-compatible LCD with a PCF8574 backpack**, using the common RS/RW/E/backlight/D4..D7 mapping.

| Display signal | Pico signal | Physical header pin |
| --- | --- | --- |
| SDA | GP4 / I2C0 SDA | 6 |
| SCL | GP5 / I2C0 SCL | 7 |

For a backpack powered at 5 V, route SDA/SCL through a bidirectional I2C level shifter: Pico side at 3.3 V, display side at 5 V, common ground. Typical backpacks pull the bus up to their supply; do not put 5 V pull-ups directly on Pico GPIO. Direct wiring is appropriate only when the complete module/bus is confirmed 3.3 V compatible. GPIO assignments remain GP4/GP5 on the Pico side either way.

The LCD uses the user-verified one-line drive setting (`0x20`). The first logical line shows MODE 1, MODE 3, or M2 followed by the flavor name. No writes are made to second-line DDRAM; physical character placement can differ from two-line operation.

`LCD_I2C_ADDRESS=0` tries 0x27 and 0x3F; set a 7-bit address explicitly for a different backpack setting. `LCD_ENABLED=0` disables the driver. Other settings and common PCF8574 control-bit masks are in `config.h`. If the backlight comes on but no characters appear, adjust the contrast potentiometer. USB `s` reports `lcd_ready` and the detected address.

The driver uses 100 kHz I2C and one bounded transaction per main-loop service. Startup/clear delays are scheduled without sleeps, transactions time out after 1.5 ms, and a disconnected display is retried every two seconds. A one-byte backpack health read every `LCD_HEALTH_CHECK_MS` (500 ms by default), and before text changes, detects power-on reset through the enable pin returning high. The driver then reinitializes and redraws the current mode even if unplug/replug occurred between checks. Unchanged text is not rewritten, so healthy idle operation does not clear or flicker the screen. The actual module still needs testing after flashing.

LCD reconnect regression test (simulated Pico/I2C functions):

```bat
cl /nologo /std:c11 /W4 /Itests\lcd_stubs /I. /Fe:build\test_lcd_reconnect.exe /Fo:build\ tests\test_lcd_reconnect.c lcd1602.c lcd1602_protocol.c display_status.c
build\test_lcd_reconnect.exe
```

The user confirmed the one-line test was clear while two-line operation was faint. One-line drive is now permanent, and the temporary test modes 4/5 have been removed. The reconnect test verifies one-line initialization and text restoration after power loss.

References: [official Pico pinout](https://pip-assets.raspberrypi.com/categories/610-raspberry-pi-pico/documents/RP-008309-DS-1-Pico-R3-A4-Pinout.pdf?disposition=inline), [PCF8574 datasheet](https://www.ti.com/lit/ds/symlink/pcf8574.pdf), [HD44780 datasheet](https://www.sparkfun.com/datasheets/LCD/HD44780.pdf).

Edit `config.h` for all GPIO assignments and tuning. Existing RGB pins are unchanged. The microphone is currently configured on **GP27 / ADC1**. For the MAX4466 module, use Pico **3.3 V**, common **GND**, and analog **OUT** to the configured ADC pin. Adjust the module's gain so loud music does not clip.

`TOUCH_PIN` is currently configured on **GP22**, active high. Set it to `-1` to disable it, or change it and `TOUCH_ACTIVE_HIGH` to match the sensor wiring. A debounced press advances the mode once; holding it does not repeatedly advance. Connect a USB serial terminal and send these single-character commands to select modes without the sensor:

| Command | Action |
| --- | --- |
| `1` or `r` | Rainbow (mode 1) |
| `2` or `m` | Bass + flavors (mode 2) |
| `3` or `b` | Alternating bass (mode 3) |
| `4` | All strips off (mode 4) |
| `5` | GP26 raw analog reading on LCD (mode 5) |
| `n` | Next mode |
| `s` | Print current mode and audio measurements |
| `f` | Manually skip flavor in mode 2 |

The touch sensor cycles modes 1 → 2 → 3 → 4 → 5 → 1. `STARTUP_MODE` uses zero-based values: `0` = mode 1, `1` = mode 2, `2` = mode 3, `3` = off, `4` = GP26 monitor. No mode is saved across power cycles.

## Audio processing and tuning

The ADC samples at 16 kHz through two chained DMA channels. Each 1024-sample frame represents 64 ms and has 15.625 Hz FFT bin spacing. Analysis removes DC bias, applies a Hann window, and runs a radix-2 FFT. Acquisition continues during analysis; if processing falls behind, the latest frame replaces the pending frame and a counter records the drop.

Red pulses use seven bands: 40–100, 100–180, 180–250, 250–500, 500–2000, 2000–4000, and 4000–8000 Hz. Each tracks its recent level, variation, and rising attacks to adapt sensitivity. Initially only bass below 250 Hz is eligible, and the lowest detected bass attack can flash immediately. Three similarly spaced hits (180–1800 ms apart, within 35% interval variation) establish a repeatable rhythm; the lowest qualifying band wins even if a higher band is louder.

After each five seconds without a detected pulse (`BEAT_FALLBACK_MS`), the cap rises **one step**: 250 → 500 → 2000 → 4000 → 8000 Hz. It never jumps directly to treble. Detected pulses restart the five-second timer, and a selected bass pulse immediately resets the cap to 250 Hz. Lower bands keep learning throughout. Mode changes and lost audio also reset the cap. This detects rhythmic attacks; it does not predict future beats or synchronize the rainbow to BPM.

The `s` command prints full-spectrum RMS, bass RMS, strongest band level/index (0–4), peak frequency, rest state, filtered `rest_avg`, running `song_avg`, output `brightness` (0–1), selected `beat_band` (0–6, or -1 before selection), eligible `beat_bands` (3–7 corresponding to caps 250/500/2000/4000/8000 Hz), fallback search state, normalized `bar` level, clipping, dropped frames, and audio-processing duration in microseconds. Processing should fit comfortably within the 64,000-microsecond frame interval; check this on the Pico. These are relative signal levels, not calibrated sound-pressure measurements.



- `MODE2_BASS_FADE_SECONDS` controls the preserved full-red pulse fade.
- `BASS_MIN_RMS`, `BASS_MIN_RISE`, `BASS_TRIGGER_RATIO`, `BEAT_RISE_RATIO`, `BEAT_NOISE_MULTIPLIER`, and `BASS_BASELINE_SECONDS` tune the shared adaptive onset detector. Consistency and cap stepping settings also remain shared.
- Microphone gain, distance, and room noise affect responses. Use the `s` command to inspect levels, clipping, and dropped frames.

The original audio-rainbow/rest profile remains in the portable processing code and regression tests but is no longer selected by modes 2/3.

The addressable volume meter and 16x2 LCD mode display are implemented. Motion behavior remains pending its hardware details.

## Build and verify

Build and flash with the existing VS Code Raspberry Pi Pico extension. Equivalent build command:

```powershell
& "$env:USERPROFILE/.pico-sdk/ninja/v1.13.2/ninja.exe" -C build
```

Firmware output is `build/lights.uf2`. Build success does not verify microphone wiring, real-time processing speed, or thresholds on physical hardware.

`tests/test_audio.c` runs the actual portable analysis/effect code against synthetic silence, tones, clipping, bass attacks, sustained bass, rest transitions, speed changes, lost audio, and timer wrap. With a native C11 compiler:

```sh
cc -std=c11 -Wall -Wextra -I. tests/test_audio.c audio_analysis.c music_mode.c mode2_flavors.c volume_bar.c display_status.c lcd1602_protocol.c -lm -o build/test_audio
./build/test_audio
```

The existing timing regression fixtures assume 30-second minimum, 180-second maximum, and 4→1-second pause thresholds. When testing with customized flavor settings, add `-DMODE2_FLAVOR_MIN_MS=30000u -DMODE2_FLAVOR_MAX_MS=180000u -DMODE2_FLAVOR_PAUSE_START_MS=4000u -DMODE2_FLAVOR_PAUSE_END_MS=1000u` (MSVC: `/D` instead of `-D`) to the test compile command. These overrides do not change the firmware settings.

With MSVC, use a Developer Command Prompt:

```bat
cl /nologo /std:c11 /W4 /I. /Fe:build\test_audio.exe /Fo:build\ tests\test_audio.c audio_analysis.c music_mode.c mode2_flavors.c volume_bar.c display_status.c lcd1602_protocol.c
build\test_audio.exe
```
