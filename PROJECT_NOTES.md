# Project notes

2026-11-19: user reports GP28 appears shorted (bias divider reading near zero) and requests alternate ADC test. Moved mode 5 ANALOG_MONITOR_PIN to GP26 / ADC0, physical pin31. GP27 remains music input. LCD pin prefix and USB status now derive from configured monitor pin rather than hard-coded GP28. User should power down, detach divider/audio from suspect GP28 and move midpoint lead to GP26, first test bias alone with audio disconnected: ~1.65V / raw2048 expected. This tests another channel of same RP2040 ADC, not an independent ADC. Build and native audio/LCD reconnect regressions passed; no hardware confirmation by agent.

2026-10-31: user changed mode 2's color-flashing flavor to one smooth rainbow strip plus one flashing rainbow strip. Replaced Color Swap with FLAVOR_RAINBOW_PULSE / LCD "rainbow pulse": strip 1 continuously runs the existing cool rainbow, random fixed speed chosen on entry; strip 2 flashes on every shared bass hit with a randomly chosen, non-repeating green/cyan/blue/magenta color held through the 350 ms fade. No longer alternates strips in this flavor; fixed red alternating mode 3 is unchanged. Preserved user's current timings/speeds. Build/native regression tests pass, including steady rainbow unaffected by hits, every-hit strip-2 trigger, color held during fade, no repeated colors, strip-2 darkness after fade while strip-1 rainbow continues, and random flavor participation. AUX/Bluetooth wiring discussion remains planning only; microphone is still GP27.

2026-10-17: user has analog input on GP28; added mode 5 to main firmware, touch cycle 1/2/3/4/5/1 and USB 5. Shows raw 12-bit ADC2 value as 28:1234 in first seven LCD cells, configurable ANALOG_MONITOR_UPDATE_MS=100ms. Entry stops microphone/DMA before selecting GP28, disables FIFO/DREQ, discards first conversion and samples once per display tick. LEDs all dark; LCD stays in working one-line mode. On returning to modes 1–3, audio_input_start now explicitly restores MIC channel, round-robin off, audio clock divider and FIFO/DREQ even if initialized previously. Supports startup directly into GP28 monitor. Status s includes gp28_raw. Build passes; added formatting/bounds and latest-reading reconnect tests. Physical analog accuracy and microphone resumption require hardware confirmation.

Latest addition: mode 2 FLAVOR_ALTERNATE_COLOR / LCD "color swap" joins random solid blue/rainbow/purple pool. Reuses alternating pulse timing: first hit strip1, next strip2; each hit randomly chooses a different green/cyan/blue/magenta color than the previous hit, stored per strip through its independent fade. Mode 3 remains fixed alternating red. New tests verify new-flavor selection, no repeated hit color, exact overlap fading without recoloring the previous pulse, fade-to-black, and leaving flavor restores normal outputs. Build/native audio tests pass. User config now min5000/max100000/pause4000→0 ms; preserved. Allowed PAUSE_END_MS=0 in validation (valid immediate gap threshold near max); no firmware timing overrides.

Latest user request: alternating bass promoted out of random mode-2 flavors into permanent mode 3; old blue/additive mode 3 removed from selection. Mode 3 uses same shared detector and independent red 350 ms fades, first hit strip 1, next strip 2; fixed_alternating bypasses all automatic flavor selection. Mode 2 random pool now solid blue/rainbow/purple. Mode 4 off zeros both analog strips, sends black strip-0 frames, stops microphone capture, retains LCD MODE 4 OFF; button cycles 1/2/3/4. Purple now reaches zero and uses average spacing across last five pulse timestamps (four intervals), rolling ring/sum, cycle=mean interval*10, eight-second startup fallback. Reject gaps beyond BEAT_MAX_INTERVAL_MS, retain last speed through silence, preserve fade phase when estimate changes; same detector/no extra FFT. User timing edits remain untouched. Native tests cover overlap, fixed mode beyond maximum age, purple zero/peak/full cycle, sliding timing window, continuity on rate change, pause exclusion, timer wrap, and existing regressions; LCD reconnect tests pass.

Latest: user confirms mode 4 one-line LCD test worked perfectly. Made function command 0x20 permanent; only first logical DDRAM row written, current mode displayed there and M2 + flavor on same line. Removed test modes 4/5 and diagnostic API; button cycles 1/2/3 again. Removed inverse bass and persistent swap flavors. New FLAVOR_ALTERNATE_BASS uses same shared detected hits: first goes strip 1, next strip 2, repeat, red on both, each timestamp-based linear fade independent at MODE2_BASS_FADE_SECONDS so pulses overlap without resetting the other strip. Entry starts dark/next=strip1; exit restores strip1 bass + strip2 companion; stale audio clears both. Preserved user timing edits min500ms/max10000ms/pause4000→100ms. Timing macros can be overridden at compile time for existing regression fixtures (30000/180000/4000/1000); main firmware uses user's values. Build and native audio/LCD tests passed after changes; physical confirmation remains user-side.

User requests tests in main firmware because their setup builds the usual main source. Replaced stand-alone diagnostic target/source with modes 4 (4 1LINE, 0x20) and 5 (5 2LINE, 0x28), selectable by existing capacitive button cycle and USB 4/5. RGB strips stay off in test modes; microphone RMS/strip 0 continue. Each entry reinitializes; no automatic alternation. Returning to modes 1–3 restores normal two-line drive and status text, with regression coverage from both diagnostic modes. Main firmware build and LCD tests pass. Use usual build/lights.uf2; no separate diagnostic build is needed. This supersedes the stand-alone instructions below.

Further LCD troubleshooting: user says reconnect garbage remains and initialized text remains faint at maximum contrast on 3.3 V; rejects inferring insufficient power from this. Created separate EXCLUDE_FROM_ALL `lcd_diagnostic` target/UF2: no audio/light animations, RGB outputs low, alternates 1L TEST / 2L TEST every eight seconds with full reinitialization and 0x20/0x28 function settings, constant backlight. Diagnostic-only driver API is guarded by LCD_DRIVE_DIAGNOSTIC; normal lighting firmware remains two-line. Compare first seven positions because one-line mode can map glass differently. This is a measurement aid, not a claimed fix or proof of supply requirements. Need user's observations from physical display.

LCD reconnect fix: user reports powering LCD at 3.3 V, contrast already maximum; unplug/replug leaves only backlight, then changing modes produces bright garbage. Found driver had no idle health check: cached READY/text survived LCD power loss, so writes could go to an uninitialized controller. Added read-only PCF8574 port checks every LCD_HEALTH_CHECK_MS=500 ms and before status writes. Every complete driver write leaves E low; power-on resets expander pins high (TI PCF8574 datasheet), allowing detection even for a quick power cycle between checks. Missing ACK retries after two seconds; detected reset immediately probes/reinitializes/redraws desired text. At most one bounded bus transaction per service remains. Simulated driver tests cover idle reconnect, reconnect immediately before mode change, prolonged absence/latest-mode restoration, no idle text rewrites, transaction bound, and timer wrap. Faint characters after successful initialization remain a separate hardware/contrast question; do not claim this fixes 3.3 V contrast.

Display identified: user first called it OLED, then reported marking "1620a" and a rear I2C-to-parallel board. Confirmed two character rows and a contrast adjustment, consistent with a 1602A LCD backpack. Implemented 16x2 HD44780 + PCF8574 driver, common P0=RS/P1=RW/P2=E/P3=backlight/P4..7=data mapping. SDA is GP4 (physical 6), SCL GP5 (physical 7), I2C0 at 100 kHz. For 5 V backpacks, advised a bidirectional I2C level shifter; do not connect 5 V bus pull-ups directly to Pico GPIO. Complete module 3.3 V compatibility is unverified.

LCD row 1 displays current mode; row 2 shows mode 2 visual flavor, plus [S] for swapped roles, or RAINBOW / BLUE + BASS for modes 1/3. Common addresses 0x27/0x3F are probed automatically, with explicit override. Firmware keeps lighting running if absent/disconnected, retries after two seconds, sends only changed characters, and bounds each write to 1.5 ms. HD44780 initialization delays are state-machine deadlines, not sleeps. USB s includes ready/address. No additional DMA or FFT.

New files: display_status.c/.h (portable fixed-width text), lcd1602_protocol.c/.h (portable PCF8574 nibble/byte encoding), lcd1602.c/.h (I2C driver/service state machine). Pico build and native tests passed, including all mode labels, flavor/swap text, truncation/padding bounds, RS/RW/enable bits, high/low nibble order, and existing regressions. Physical LCD operation remains untested by the agent.

Latest mode 2 redesign: strip 1's bass algorithm and 350 ms pulse fade remain unchanged. A separate portable `mode2_flavors.c/.h` controller renders the companion strip. User confirmed 30-second automatic lockout, required no-hit pause decreasing linearly from 4 seconds at lockout end to 1 second at three minutes, and forced change at three minutes. A qualifying rest changes flavor ONLY when the next actual strip-1-detector hit arrives; no separate volume threshold. ADC loss clears pause tracking. Random choices exclude the last selected flavor.

Five flavors: solid blue (0.75), cool rainbow with random fixed entry speed (0.015–0.12 cycles/s), blue inverse of complete bass envelope (1-red_level), one-time swap of bass/companion physical outputs, and dim purple breathing (0.03–0.20 level, 8 s period). User confirmed swaps persist through later flavors until another swap. Swap preserves the current visual's speed AND phase; it is not toggled every frame. Mode exit/reentry resets to solid blue and normal routing. Strip 0 and mode 3 remain unchanged, including user's current BLUE_BRIGHTNESS_AT_AVERAGE=0.75; tests were adjusted to respect that configuration rather than assume 0.50.

Mode 2's outputs render at 10 ms to keep inverse bass and animations smooth. No extra FFT/DMA is added. USB `f` manually selects a new flavor (lockout override); `s` exposes flavor, visual, routing, age, pause threshold, rest flag, fixed rainbow speed, and change count. Timings, speeds, and brightness limits are in `config.h`. Future optional idea: a slow cyan/teal breathing flavor with a gentle bass swell; not implemented.

Verification: final Pico build completed without warnings; native tests passed for lockout edges, decreasing pause threshold, resumed-rest-only changes, hard timeout with continuing beats or no audio, missing-capture exclusion, fixed randomized speed, persistent one-shot swaps with preserved animation phase, inverse mapping, purple range, no-repeat random selection, timer wrap, and all existing audio/volume-meter regressions. Firmware not flashed by the agent.

Latest mode reassignment: user requested preserving old mode 3 as mode 2 before changing mode 3 bass. Both modes now use the same blue-volume strip 2 (30-second room reference, instant rises, 600 ms release, strip 0 refresh tick). Mode 2 uses the old full-red pulse behavior, preserving the user's current 0.35-second fade under renamed MODE2_BASS_FADE_SECONDS. Mode 3 adds MODE3_BASS_HIT_ADD=0.25 per detected hit, capped at 1; decays at MODE3_BASS_DECAY_FLAT=0.10 plus MODE3_BASS_DECAY_FRACTION=0.25 times CURRENT brightness, per second. Strip 0, shared onset selection, five-second cap stepping, and mode 1 are unchanged. Mode 2's former audio rainbow is replaced by the preserved blue profile as requested. USB commands remain 2/m and 3/b, with updated names.

Build/native tests passed for additive first hit and stacking, saturation, per-second flat/proportional decay, eventual zero without negatives, reset, preserved pulse profile, identical blue brightness and beat-band selection across modes 2/3. No flashing was performed.

Latest mode 3 change: user found strips 1/2 too flashy and requested slower downward fades with unrestricted upward response. Added MODE3_BASS_FADE_SECONDS=0.75 and BLUE_RELEASE_SECONDS=0.60. Bass attacks still jump to full; blue upward volume changes are immediate, downward changes slew toward the current target without undershoot. Blue stays synchronized with strip 0's display ticks. Strip 0 and modes 1/2 are unchanged. Silence now fades mode 3 blue out; stale microphone data still forces it off immediately. Firmware build/native tests pass, including exact release rates, immediate upward interruption, and unchanged beat selection/cap across both audio modes.

Latest terminology/response change: user calls the eight-pixel addressable volume meter **strip 0**. Mode 3 blue (strip 2) now reacts to the latest 40–3000 Hz frame without the rest detector's 192 ms averaging or brightness ramps, while retaining its 30-second room-volume reference. It keeps 50% at the reference and proportional dimming below it; above-reference slope is BLUE_VOLUME_CONTRAST=1.0, reaching 75% at 1.25x and full at 1.5x. Physical blue PWM updates happen on the same successful strip 0 transmit tick (`VOLUME_BAR_UPDATE_HZ`, default 10 Hz); strip 1 keeps 10 ms pulse/fade updates. Missing audio clears both strip 0/blue on that tick. Existing modes and shared bass detection remain unchanged.

Verification for this change: Pico firmware build and native tests pass, including a one-frame blue accent/drop, equal response to the same relative accent in different room levels, and the retained 30-second averaging coefficient. Hardware responsiveness still needs checking after flashing.

User confirms the GP15 eight-LED strip works with the WS2812/GRB default. Requested a sharper/flickery meter with configurable updates around 10 Hz: added VOLUME_BAR_UPDATE_HZ=10 and disabled extra attack/release smoothing by default (both time constants zero, optional smoothing remains configurable). Previous 32 ms display refresh was already faster, but its 200 ms release smoothed away fast changes. Audio measurement still updates every 64 ms; higher display rates do not increase microphone measurement rate.

Latest hardware/update: user installed 8 individually addressable LEDs on GPIO15; strip is unlabeled and model unknown (found in a box). Added configurable WS2812-compatible 800 kHz GRB driver as an unverified default, with RGB-order and RGBW options. A nonblocking PIO state machine preloads the entire frame into its joined FIFO before transmission, avoiding mid-frame interrupt gaps without masking ADC interrupts. Volume bar runs in every mode: bottom LED 0, four green, two yellow, two red, fractional leading pixel, 15% pixel drive default. Reverse/range/brightness/timing are configurable. Uses full-spectrum relative microphone RMS; mode 1 measures RMS without FFT. Stale audio clears the bar. No extra DMA channel is used.

Blue mode now uses BLUE_SONG_AVERAGE_SECONDS=30.0 (exponential smoothing, fixed memory/work), while mode 2 remains at 3 seconds. Its quiet-playback rebase delay is also 30 seconds so a short quiet section cannot bypass the longer reference. Native tests and Pico build passed, including volume bar layout/fill/stale/timer wrap and the exact 30-second smoothing coefficient. Physical LED protocol/color order/direction still need checking on the installed strip.

New source files: volume_bar.c/.h (portable RMS-to-bar rendering), addressable.c/.h (PIO transport), addressable.pio (WS2812-compatible timing, adapted from official Pico example). Official reference: https://github.com/raspberrypi/pico-examples/blob/master/pio/ws2812/ws2812.pio .

Mode 3 added at user request: same shared strip 1 bass detector/red pulse/fade as mode 2; strip 2 is fixed blue and uses filtered current RMS / running song RMS scaled by 0.5 (50% at average, 25% at half, 100% at twice, with clamping and short ramps). Uses 40–3000 Hz audio and the existing three-second gated average. The blue profile bypasses mode 2's binary rest gate; silence/noise-floor and stale-audio shutdown remain. Touch cycles all three modes. USB `3`/`b` selects blue, numeric 1/2 select existing modes, and STARTUP_MODE=2 selects blue at boot. Mode changes reset shared audio/effect state as before. No extra FFT, sampling buffer, or independent beat implementation was added.

Mode 3 verification: firmware builds; native tests pass for 50% at average, proportional dimming/brightening and saturation, brightness through a mode-2-style rest, high-frequency noise rejection, and identical strip 1 pulse/fade/band-cap state in both audio modes. Not flashed or hardware-tested by the agent.

Latest beat-cap change: user requests bass-first detection with a 250 Hz cap, raised only every five seconds without a detected pulse. Implemented staged caps 250/500/2000/4000/8000 Hz. Each detected pulse restarts the step timer; a selected bass pulse resets the cap to 250 Hz. Mode reset/stale audio also reset the cap. `s` reports eligible `beat_bands`. This supersedes the earlier three-second unrestricted fallback.

User also asked whether fullness/held-note detection is possible. Research/design only for that part: spectral flux measures change across spectra (https://www.mathworks.com/help/audio/ref/spectralflux.html); sustained energy plus low flux and stable tonal peaks can suggest a held tone. Band coverage/energy spread can approximate fullness, with noise/hum guards. Reusing existing FFT/band data is feasible; a seven-band proxy is cheaper but less specific than tracking FFT-bin peaks. No fullness/held-note feature or new visual response has been added yet.

Implemented 2026-10-16: music-mode strip 2 now scales brightness from the configured quiet floor to a separate three-second exponential active-audio power average, capped at full at/above that reference. Both measurements reuse 40–3000 Hz filtered audio. Rest/noise frames do not drag the reference down; persistent quieter active playback can rebase after five seconds. Brightness ramps over short attack/release times; rests/missing samples switch off immediately. The existing rest timeout releases hue progression, but silence remains dark under the new brightness rule. USB `s` now includes `song_avg` and `brightness`. Rainbow-only mode and red pulse behavior are preserved.

Verification: Pico firmware build and native tests passed, including brightness at/below/above average, exclusion of high-frequency level from brightness, frozen reference during noise/rest, quieter-track relearning, and immediate dark/reset on stale audio. Actual brightness and thresholds still require physical listening/lighting checks.

Research added 2026-10-16: see `AUDIO_RESEARCH.md` for a sourced proposal for a gated recent-song level estimate (EBU timing/gating references, noise-floor handling, Pico resource estimates). Research only; no firmware change was requested or made in that turn.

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
- Both rainbow modes omit red/orange/yellow. User subsequently requested slowing the return to match the sweep; both directions now take half of each cycle through green/cyan/blue/magenta. Red bass flashes remain unchanged.
- Rest detection was clarified: a sudden volume drop must immediately turn strip 2 off until sound returns or a timeout expires. Added relative RMS-drop detection (default <=45% of previous frame and recent baseline), latched recovery threshold (65% of pre-drop volume, at least REST_EXIT_RMS), and a configurable two-second timeout.
- Absolute noise-floor detection remains a fallback for gradual fades. After timeout, continued quiet cannot repeatedly retrigger the absolute fallback until sound returns. Startup silence and missing audio remain off. Preserve/hold hue while off and resume smoothly. Actual microphone thresholds still need hardware tuning.
- Latest user clarification: rest checking must use an average and ignore very high frequencies. Implemented 40–3000 Hz spectral power with a three-frame (~192 ms) moving average, compared to a slower 1.5-second average reference. Recovery and quiet-floor checking use the same filtered average; the two-second timeout remains.
- Latest pulse behavior: per-band adaptive onset thresholds and interval consistency tracking across 40–100, 100–180, 180–250, 250–500, 500–2000, 2000–4000, and 4000–8000 Hz. Prefer the lowest repeatable band after three similarly spaced hits. Immediate bass-onset response remains during learning; after three seconds without a pulse, allow higher bands. Continue monitoring bass to reclaim priority when a lower consistent rhythm returns. This is rhythmic onset selection, not predictive BPM tracking.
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
- Rainbow uses elapsed-time phase progression at 0.05 cycles/second, updating approximately every 10 ms. Equal forward and return sweeps now take 10 seconds each. Music mode's speed range was likewise halved to avoid accelerating the forward sweep when slowing the return.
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
- Initial music implementation ELF size was 42,392 bytes of text and 27,956 bytes of BSS, before subsequent rest-detector updates. Performance headroom still needs physical measurement. Configured-touch and music-startup branches also passed cross-compiler syntax checking with temporary compiler defines (no change to default wiring).
- After the user's rest-detector clarification, firmware rebuilt successfully and expanded native tests passed: sudden drops above the absolute threshold, residual noise rejection, recovery, timeout without repeated quiet triggering, rearming after a short returning sound, gradual-quiet fallback, and missing-audio timeout safety.
- Latest filtered-average/adaptive-beat revision also built successfully. Native tests passed for 6 kHz exclusion from rest levels, single-frame dip rejection, averaged rest/recovery/timeout, weaker lowest-band priority, sustained-tone rejection, quieter beats below the old fixed floor, delayed treble fallback, bass reacquisition, and irregular rhythm rejection. Hardware performance and sensitivity still need checking on the Pico.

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
