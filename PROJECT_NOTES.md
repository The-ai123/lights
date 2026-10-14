# Project notes

Updated: 2026-10-14. Source observations and user-confirmed hardware/plans are distinguished below. Update these notes as the design develops.

## User-confirmed hardware and goals

- Controller is a Raspberry Pi Pico.
- Two non-addressable RGB LED strips are driven through six transistors, one per RGB channel per strip, controlled by six Pico GPIOs.
- A capacitive touch sensor serves as a button for cycling modes.
- A motion sensor is connected.
- A sound threshold sensor is currently connected and will be replaced with a microphone.
- A short individually addressable LED strip will be added primarily as an information display, for example motion timeout remaining or room sound level.
- An OLED will be added to display the current mode, with a possible audio visualizer if performance permits.
- First development priority: connect the microphone and use FFT frequency bands to produce a music-synchronized mode for the two main RGB strips.
- The user reports that the current program works and flashes it using the VS Code Raspberry Pi Pico extension.
- Selected microphone: WWZMDiB MAX4466 electret microphone amplifier module (3-pack product). Plan for analog ADC input; exact vendor board schematic has not been verified.
- Sensor GPIOs will be provided later. User requests configurable defines in the meantime; do not treat placeholder pin assignments as confirmed wiring.
- User subsequently edited the configuration: microphone GP27 / ADC1 and capacitive touch GP22, active high. These assignments were preserved when initializing Git.
- Mode selection and sensor handling existed in an older MicroPython project, with a switch-style mode dispatcher. They need reimplementation in this C project; no missing C sensor implementation is implied.
- Planned peripheral models and power details remain unconfirmed.

## Initial music mode requirements

- Main strip 1: red, normally off, jumps to full brightness on bass hits and fades back to off. Fade duration and detection sensitivity should be easy to tune.
- Main strip 2: retain a smooth rainbow; the strength (level) of the strongest frequency band controls rainbow speed. Stronger signal means faster hue cycling. User selected speed rather than brightness; BPM tracking is deferred.
- User requested skipping yellow and red in rainbow effects. Both modes now sweep green/cyan/blue/magenta, then briefly return through cool hues (8% of a cycle) to maintain continuity while omitting red/orange/yellow. Red bass flashes remain unchanged.
- Strip 2 must turn off when a musical rest is detected. Initial interpretation: audio stays below a configurable activity threshold for a short configurable hold time. A microphone cannot directly distinguish musical rests from other room sounds; tune the noise floor and threshold on the actual hardware.
- Implemented separate silence-entry and activity-resume thresholds (hysteresis) to avoid flicker. Preserve hue and pause its progression during a rest, then resume smoothly when audio returns; user approved the described mode before implementation.
- Addressable strip: volume meter filling from bottom to top, with fixed green, yellow, and red sections in that order.
- Expect multiple modes with further tuning over time; keep mode behavior separate from audio acquisition and analysis.
- FFT low-frequency energy can trigger red pulses. BPM tracking is deferred and should not be included in the first implementation.
- Implemented architecture: continuous 16 kHz ADC sampling using chained DMA, 1024-sample Hann-windowed radix-2 FFT, DC removal, bass onsets, strongest-band level, and overall RMS. Actual processing duration is exposed over USB but has not been benchmarked on hardware.
- Broad frequency bands use mean power per bin to normalize different band widths. Strongest-band level is smoothed for speed control; RMS thresholds and hold timing stabilize rest detection.
- Volume meter measures relative microphone signal level, not calibrated sound pressure level. Gain, placement, and room conditions affect its response.
- Start with configurable microphone ADC pin, sensor pins/polarities, bass band, thresholds, fade timing, strongest-band level-to-speed mapping, minimum/maximum rainbow speed, rest thresholds/hold time, and meter range. Disable unwired features rather than activating arbitrary placeholder GPIOs.
- Evaluate OLED visualization after measuring audio-processing and display-update budgets.

## Reference material checked

- MAX4466 IC datasheet: https://www.analog.com/media/en/technical-documentation/data-sheets/MAX4465-MAX4469.pdf (IC supply range 2.4..5.5 V; does not verify this vendor module's complete design).
- Official Pico analog microphone example: https://github.com/raspberrypi/pico-examples/blob/master/adc/microphone_adc/microphone_adc.c
- Official Pico ADC/DMA example: https://github.com/raspberrypi/pico-examples/blob/master/adc/dma_capture/dma_capture.c
- Intended wiring approach: module VCC from Pico 3.3 V, common ground, analog OUT to an available exposed ADC GPIO (26, 27, or 28), subject to vendor board verification and final pin map.

## Purpose and current behavior

- Small C firmware project named `lights`, version 0.1, using the Raspberry Pi Pico SDK.
- Configured board: `pico`; existing CMake cache targets `rp2040` in Release mode.
- `lights.c` initializes PWM and dispatches two modes: original rainbow (default) and music. Audio sampling/analysis and music effects live in separate modules.
- Output 1: red GPIO 18, green GPIO 20, blue GPIO 19. Output 2: red GPIO 12, green GPIO 11, blue GPIO 13. These are GPIO numbers, not physical header pin numbers.
- Each PWM slice uses wrap 65535. No clock divider or explicit PWM frequency is configured by the application.
- Color levels are clamped to 0..1 and scaled directly to PWM duty cycle. No gamma correction, channel calibration, brightness cap, or polarity inversion is implemented.
- Original rainbow uses elapsed-time hue progression at 0.1 cycles/second, updating approximately every 10 ms. Both outputs show identical fully saturated colors.
- Music mode implements the red bass pulse/fade and strongest-band level controlling strip 2 rainbow speed, plus rest hysteresis/hold time and paused hue during rests.
- Debounced capacitive sensor input cycles modes once per press; current `TOUCH_PIN` is GP22, user-configured. Set to -1 to disable it. Motion behavior, networking, and saved settings are not implemented.
- USB standard I/O is enabled; UART is disabled. Commands: `r` rainbow, `m` music, `n` next, `s` diagnostics. `STARTUP_MODE` can choose music at boot; default is original rainbow.

## Source map

- `lights.c`: PWM helpers, RGB setters, HSV conversion, mode dispatch, touch debounce, USB controls, and main loop.
- `config.h`: GPIO defines, startup mode, audio settings, and effect thresholds/timing.
- `audio_input.c/.h`: continuous ADC acquisition through two chained DMA channels, interrupt snapshot publication, and dropped-frame counter.
- `audio_analysis.c/.h`: portable FFT and audio features, including RMS for the future volume meter.
- `music_mode.c/.h`: portable bass-onset detection, red envelope, speed smoothing, rest detection, and hue progression.
- `tests/test_audio.c`: native tests of the actual FFT/effect modules against synthetic audio and timing scenarios.
- `README.md`: wiring, mode selection, tuning, build, and test instructions.
- `CMakeLists.txt`: SDK setup, executable, library links, PIO header generation, and firmware output generation. Preserve the marked Pico VS Code extension integration block when editing.
- `blink.pio`: SDK example blink program. Its header is generated by CMake, but the application does not include or use it.
- `pico_sdk_import.cmake`: SDK import helper, not application logic.
- `.vscode/`: Pico extension settings, compiler configuration, Ninja build task, picotool run task, and OpenOCD flash/debug tasks.
- `lib/`: empty when inspected.
- `build/`: generated build files and existing `.uf2`, `.elf`, `.bin`, `.hex`, map, and disassembly artifacts. Existing artifacts do not establish that the current source runs correctly on the hardware.

## Development setup

- Windows workspace: `C:\stuff\lights\lights`.
- SDK 2.3.1, Arm toolchain `15_2_Rel1`, picotool 2.3.1, Ninja 1.13.2, and CMake 4.3.4 are referenced in project/editor configuration beneath the user's `.pico-sdk` directory.
- Existing build command from the VS Code task, expressed in PowerShell:

  ```powershell
  & "$env:USERPROFILE/.pico-sdk/ninja/v1.13.2/ninja.exe" -C build
  ```

- CMake compiles C11 and C++17. IntelliSense instead lists C17/C++14; align if editor diagnostics become misleading.
- Linked libraries include `pico_stdlib`, `hardware_i2c`, `hardware_pio`, `hardware_timer`, `hardware_pwm`, `hardware_adc`, and `hardware_dma`. I2C and PIO remain unused scaffold pending peripherals.
- `.gitignore` ignores `build`. Git was initialized at the user's request, with an initial commit preserving the music-mode implementation and their GPIO changes, followed by a commit for the rainbow palette update. No remote or push was requested.
- No applicable AGENTS.md was found during orientation. README and native audio tests were added during implementation.
- Music-mode firmware built successfully with the configured Pico SDK/toolchain. Native MSVC C11 tests passed for FFT tones/DC/clipping, bass onset/fade, sustained bass rejection, rest/hysteresis, speed response, stale frames, and timer wrap. Firmware has not been flashed or tested on physical hardware.
- Final ELF size: 42,392 bytes of text and 27,956 bytes of BSS. Performance headroom still needs physical measurement. Configured-touch and music-startup branches also passed cross-compiler syntax checking with temporary compiler defines (no change to default wiring).

## Questions to resolve with the user

1. Which GPIOs are occupied by the capacitive, motion, and sound threshold sensors, and are any reserved for planned peripherals? User will provide later; use configurable defines meanwhile.
2. What addressable strip model, LED count, and OLED model/interface are planned? Confirm when needed for implementation.
3. What are the motion timeout and desired interaction between motion state, manually selected mode, and music mode? Confirm when rebuilding sensor behavior.

## Guidance for future work

- Keep confirmed code behavior separate from hardware assumptions; increasing duty cycle is currently treated as increasing brightness, but wiring polarity is unconfirmed.
- The two outputs have separate setters, so independent colors are possible in code even though the current loop synchronizes them.
- Check PWM slice sharing before changing per-channel frequency or initialization: multiple GPIOs can share a slice.
- Confirm hardware and desired behavior before changing pin assignments, polarity, brightness, or flashing the board.
- Avoid treating generated `build/` files as source or deleting the unused PIO scaffold without a reason arising from the requested work.
