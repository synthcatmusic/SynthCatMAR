# Harmonic saturation controls — Phase 5.3

Standalone control layer; no active routing, parameter IDs, state format, GUI or version changes. Proposed control ranges and morph semantics are reviewable design choices, not yet exposed to users.

| Control | Range | Default |
|---|---|---|
| Drive | 0 to +24 dB | 0 dB |
| Mix | 0 to 100% | 100% |
| Character | -100 to +100% | 0% |
| Harmonic intensity | 0 to 100% | 100% |
| Output | -24 to +12 dB | 0 dB |

Targets clamp to the listed limits; nonfinite values fall back to their defaults. Drive/output are converted to linear gains when targets are supplied. All five controls ramp linearly in their internal domains over ceil(0.020 * clock rate) samples, landing exactly on the target. Repeated equal target snapshots do not restart ramps; new targets ramp from the current value. The ramp is linear in gain, not dB. Invalid rate uses 48 kHz. A valid clock is 8 kHz to 2 MHz; prepare on a quiescent stream. Advance once per frame (shared across channels), at the actual consumer clock. No per-sample pow, dynamic allocation or locks in source. Coherent target publication from APVTS and time alignment of controls at different clocks are future integration work.

Character morphs the selected fixed model toward its predecessor (-1) or successor (+1) in the cyclic list Tube, Tape, Transformer, Clean. At 0 it is the exact selected model. This is a linear interpolation of transfer outputs, not an analog circuit or guaranteed perceptual scale. Harmonic intensity scales the nonlinear residual: wet = x + intensity*(morphedShape(drive*x)/drive - x). Dividing by drive preserves theoretical small-signal slope, not perceived loudness. At intensity zero the sanitized wet input is returned. Core input clamping still applies. Mix is a separate linear interpolation between already time-aligned dry and wet paths, multiplied by output gain. Without time alignment, intensity and mix can be partly redundant; neither is a bypass when other processing/gain is present. No ceiling or DC rejection is claimed. Mix accepts ordinary finite audio samples, not arbitrary double-max signals. Controlled functions require valid frames from the smoother.

The fixed-factor oversampler is not connected to this control layer yet. Future integration must preserve shared channel timing, oversampling transitions, model transitions, DC rejection, latency reporting and dry/wet alignment. No APVTS atomics or host automation implemented here.

## Validation

GCC 14.2.0 standalone: 68 checks, zero failures with optimized -Werror build and with AddressSanitizer/UndefinedBehaviorSanitizer. Seven clock rates (44.1/48/88.2/96/176.4/192 kHz and 1.536 MHz), exact endpoint, repeated targets, retarget, invalid target/rate, all four model morph endpoints, intensity, aligned mix, and four Python reference samples (2e-12 absolute tolerance). Ramp reference uses a closed-form linear interpolation. The unchanged Phase 5.1 core matches blob 4e4661323bc2cd08f1d488e4ae0ce2f287fd9b82. JUCE allocation case added, not run locally. No full plugin build, measured realtime deadline, host automation, audible artifact test or full rate/factor matrix yet. Build #30 for Phase 5.2 was still in progress at initial check; no claim it passed.

    python tools/reference/saturation_controls_reference.py
    g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_CONTROLS_STANDALONE Source/Tests/SaturationControlsTests.cpp -o controls-test
    ./controls-test
    g++ -std=c++17 -O1 -g -fsanitize=address,undefined -DSYNTHCAT_CONTROLS_STANDALONE Source/Tests/SaturationControlsTests.cpp -o controls-san
    ./controls-san

Next: 5.4 DC management and documented gain compensation. Keep main unchanged.
