# Pico RGB lights

Two modes drive the existing transistor-controlled RGB strips:

- **Rainbow (startup default):** both strips share the original smooth 10-second rainbow.
- **Music:** strip 1 flashes full red on bass onsets and fades out over 250 ms. Strip 2 stays a smooth rainbow; the level of the strongest frequency band controls its speed. It turns off during a detected rest, pauses its hue, and resumes from that color when sound returns. BPM tracking is deferred.

Both rainbow effects skip red, orange, and yellow: they sweep green → cyan → blue → magenta, then briefly return through blue/cyan to green. The return takes 8% of each cycle, configurable with `RAINBOW_RETURN_FRACTION`. Colors remain continuous at the turnaround and cycle boundary. The music mode's red bass pulses are unchanged.

## Wiring and mode selection

Edit `config.h` for all GPIO assignments and tuning. Existing RGB pins are unchanged. The microphone is currently configured on **GP27 / ADC1**. For the MAX4466 module, use Pico **3.3 V**, common **GND**, and analog **OUT** to the configured ADC pin. Adjust the module's gain so loud music does not clip.

`TOUCH_PIN` is currently configured on **GP22**, active high. Set it to `-1` to disable it, or change it and `TOUCH_ACTIVE_HIGH` to match the sensor wiring. A debounced press advances the mode once; holding it does not repeatedly advance. Connect a USB serial terminal and send these single-character commands to select modes without the sensor:

| Command | Action |
| --- | --- |
| `r` | Original rainbow |
| `m` | Music mode |
| `n` | Next mode |
| `s` | Print current mode and audio measurements |

Alternatively, set `STARTUP_MODE` to `1` to boot directly into music mode. No mode is saved across power cycles.

## Audio processing and tuning

The ADC samples at 16 kHz through two chained DMA channels. Each 1024-sample frame represents 64 ms and has 15.625 Hz FFT bin spacing. Analysis removes DC bias, applies a Hann window, and runs a radix-2 FFT. Acquisition continues during analysis; if processing falls behind, the latest frame replaces the pending frame and a counter records the drop.

Five bands span 40–250, 250–500, 500–2000, 2000–4000, and 4000–8000 Hz. The strongest band is compared using mean power per bin so wide bands do not automatically dominate. Bass detection uses total energy in the configurable bass range, a recent baseline, a rising-edge threshold, and a retrigger cooldown. This is bass-onset detection, not beat/BPM estimation.

The `s` command prints DC-removed RMS level, bass RMS, strongest band level/index, peak frequency, rest state, clipped sample count for the latest frame, dropped frame count since music mode was entered, and the latest analysis duration in microseconds. Analysis should fit comfortably within the 64,000-microsecond frame interval; check this on the Pico. Band indices are 0–4. These are relative signal levels, not calibrated sound-pressure measurements.

- Tune `REST_ENTER_RMS` above the quiet room's microphone noise. Keep `REST_EXIT_RMS` higher to prevent flicker. `REST_HOLD_MS` controls how long a quiet passage must last before strip 2 switches off. At the default frame size, rest detection takes approximately 120–192 ms after the first quiet frame, plus frame acquisition/processing delay.
- Tune `BASS_MIN_RMS`, `BASS_TRIGGER_RATIO`, and `BASS_MIN_RISE` to reject noise while picking up bass attacks. `BASS_RETRIGGER_MS` limits repeat flashes; `BASS_FADE_SECONDS` sets the fade duration.
- Tune `MUSIC_FULL_SPEED_LEVEL` to the observed strongest-band level at loud music. Lower values reach full speed sooner. Minimum/maximum rainbow speeds are cycles per second.
- Levels depend on microphone gain, distance, and the room. Ambient conversation or noise can also wake the music mode. Inspect `clipped` and reduce microphone gain if needed.

Audio features include overall RMS for the future bottom-to-top green/yellow/red volume meter. The addressable-strip driver, OLED, and motion behavior are pending their hardware/interface details; they are not enabled by placeholder GPIOs.

## Build and verify

Build and flash with the existing VS Code Raspberry Pi Pico extension. Equivalent build command:

```powershell
& "$env:USERPROFILE/.pico-sdk/ninja/v1.13.2/ninja.exe" -C build
```

Firmware output is `build/lights.uf2`. Build success does not verify microphone wiring, real-time processing speed, or thresholds on physical hardware.

`tests/test_audio.c` runs the actual portable analysis/effect code against synthetic silence, tones, clipping, bass attacks, sustained bass, rest transitions, speed changes, lost audio, and timer wrap. With a native C11 compiler:

```sh
cc -std=c11 -Wall -Wextra -I. tests/test_audio.c audio_analysis.c music_mode.c -lm -o build/test_audio
./build/test_audio
```

With MSVC, use a Developer Command Prompt:

```bat
cl /nologo /std:c11 /W4 /I. /Fe:build\test_audio.exe /Fo:build\ tests\test_audio.c audio_analysis.c music_mode.c
build\test_audio.exe
```
