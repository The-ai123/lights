# Adaptive song-level estimate for rest detection

Research date: 2026-10-16. Proposal only; firmware was not changed for this research request.

## Finding

The Pico can estimate the recent level of music-like audio using the FFT already running. It cannot identify the current song or reliably separate music from speech with this estimator. A frequency-limited, noise-aware, gated level reference should improve on the current 1.5-second reference, which continues moving downward during rests.

There is no universal music-only frequency range or absolute microphone voltage representing music. Instrument fundamentals and harmonics overlap speech and other room sounds. Gain, distance, speakers, and placement change the measurement.

## Sources and established numbers

- EBU Tech 3341 (November 2023): https://tech.ebu.ch/docs/tech/tech3341.pdf . Sections 2.2–2.3 specify momentary and short-term integration windows and relative programme-level gating. Useful reference values: 400 ms momentary, 3 s short-term, -10 LU relative gate. These describe a weighted loudness standard, not a music/rest detector; using unweighted FFT power with similar timing does not implement LUFS.
- ITU-R BS.1770-5 status/reference: https://www.itu.int/rec/R-REC-BS.1770-5-202311-I/ . Current published revision listed as November 2023. EBU's document supplies the gating details used here.
- Shure instrument fundamentals/harmonics explanation and frequency-range chart: https://www.shure.com/damfiles/default/global/documents/publications/en/performance-production/microphone_techniques_for_live_sound_reinforcement_english.pdf-3df433145fca686a736beeb5da588efa.pdf . Supports treating band selection as an application tradeoff, not a way to isolate all music from room noise.
- RP2040 specifications: https://www.raspberrypi.com/products/rp2040/specifications/ . Two Cortex-M0+ cores, up to 133 MHz, 264 kB SRAM. The incremental level tracker needs no second FFT or additional audio samples.

## Proposed initial parameters (engineering choices, not prescribed by a standard)

| Item | Starting point | Reason |
| --- | --- | --- |
| Rest frequency range | Keep current 40–3000 Hz | Reject rumble/DC and very high frequencies; will miss treble-only passages by design. |
| Fast level | Four existing 64 ms frames = 256 ms | Average power, reject momentary dips, retain quicker lighting response than a full 400 ms meter window. |
| Song reference | Gated average over approximately 3 s of recent history | Track active music while excluding rests and the measured noise floor. About 47 scalar frame powers, not stored audio. |
| Background margin | 6 dB above estimated noise power | Initial signal-versus-noise guard; tune in the room. |
| Rest entry | Fast level 10 dB below song reference | Inspired by the programme gating offset; must be validated as a lighting threshold. |
| Recovery | Fast level 6 dB below reference, above noise margin | Hysteresis; recovery threshold is higher than rest-entry threshold. |
| Existing forced resume | Keep 2 s | Preserve the user's timeout behavior. |

Always average linear power, then compare power ratios. -10 dB is 0.10 times power (0.316 times RMS amplitude); -6 dB is approximately 0.251 times power (0.501 times RMS amplitude). The existing 0.45 RMS drop ratio is about -6.94 dB. Do not confuse a percentage of RMS amplitude with the same percentage of power.

## Suggested implementation

1. Reuse FFT-band powers and subtract estimated background power per band, clamped at zero. Sum the retained bands; avoid equal-normalizing quiet bands because that can amplify hiss relative to actual music.
2. Maintain a fast moving power average and a longer gated music reference. Bootstrap the reference from initial clearly active audio before applying a relative gate.
3. Exclude rest/noise windows from reference updates, or freeze the last good reference during a detected rest. Do not let the definition of normal music collapse toward silence while the detector waits for recovery.
4. Learn room noise from a known quiet interval when available. A low-percentile estimate can help during operation but may mistake sustained quiet music for noise; it needs slow updates and bounds.
5. Use the relative rest/recovery ratios and existing timeout. Relearn after prolonged silence or a sustained playback-level change so a quieter new track or volume adjustment does not leave an old high reference latched indefinitely. This does not infer actual track boundaries.
6. Optional later extension: slowly learn which broad bands repeatedly exceed their noise floors over 10–15 s, and weight those bands more. Keep weights fixed across a candidate rest and give them bounded influence; learning a new profile during silence can conceal the rest. The timing and weights are experimental.

## Resource estimate and validation

At 16 kHz with 1024-sample blocks, there are about 15.6 analysis updates per second. A 47-entry single-precision power history is 188 bytes. Ring sums and a few per-band state variables can keep the basic tracker below roughly 1 kB. Power-ratio comparisons avoid per-frame logarithms and extra square roots; incremental CPU work should be small compared with the FFT, but real-time headroom still requires the Pico's `analysis_us`/dropped-frame diagnostics.

Test with quiet/loud tracks, a playback-volume change, isolated loud sounds, continued high-frequency hiss during a rest, treble-only passages, conversation, and long silence. The microphone cannot reliably distinguish overlapping speech and music with this level-only method.
