# Harmonic saturation oversampling — Phase 5.2

Standalone fixed-factor streaming core, no active routing, parameter or host latency changes. One instance per channel. The model and factor must not change in a running stream; future integration must implement state transitions, DC management and delay alignment. Invalid factor defaults to x2. Input is sanitized and clamped as in Phase 5.1; filter output may exceed unity. No true-peak ceiling claim.

## Design

Cascaded x2 interpolation and decimation using a symmetric 129-tap Kaiser-windowed halfband FIR (beta 9), centre 0.5, odd taps normalized to total 0.5. Zero insertion, interpolation gain 2, symmetric paired sums, even-phase decimation. Nonlinearity evaluated once per high-rate sample at the innermost stage. Double precision fixed ring buffers; compile-time bounded recursion; no allocation or locking in the source. 12,344 bytes per channel measured on GCC x64, including storage for all three stages. Reset is quiescent-only. No block-length dependency. Linear diagnostic round trip is not a bypass.

| Factor | Integer delay (base samples) | Delay at 48 kHz |
|---|---:|---:|
| x2 | 64 | 1.333 ms |
| x4 | 96 | 2.000 ms |
| x8 | 112 | 2.333 ms |

Delay = 128*(1-1/factor), verified by linear impulse peak, not a claim that nonlinear transient peaks align exactly. First-stage passband up to 20 kHz at base 44.1 kHz: -0.000199 to +0.000303 dB. First-stage maximum stopband above 24.1 kHz: -89.149 dB (131072-point NumPy FFT, not continuous-frequency bound). Linear round-trip gain at 20 kHz/44.1 kHz within +/-0.005 dB in C++ for all factors. Higher base rates increase the absolute transition frequency.

## Selected folded-harmonic measurements

Independent NumPy direct convolution, 48 kHz, input sine peak 2, discard 512 samples, measure 4032 coherent samples. Values in dBFS (peak amplitude), not THD, broadband alias energy or guaranteed rejection. Multiple harmonic orders can share a bin. For 7 kHz input, the folded fifth at 13 kHz illustrates x2; for 17 kHz input, the folded fifth at 11 kHz illustrates x4, and the folded eleventh at 5 kHz illustrates x8.

| Model | 7k/13k raw | x2 | 17k/11k raw | x4 | 17k/5k raw | x8 |
|---|---:|---:|---:|---:|---:|---:|
| Tube | -29.64 | -124.62 | -29.64 | -123.88 | -84.56 | -192.42 |
| Tape | -28.86 | -126.27 | -28.86 | -125.12 | -60.78 | -162.57 |
| Transformer | -26.53 | -117.82 | -26.53 | -125.97 | -44.87 | -151.23 |
| Clean | -26.21 | -120.52 | -26.21 | -119.93 | -48.27 | -153.37 |

C++ verifies >60 dB reduction relative to raw for each selected factor/model/bin. This deliberately does not imply monotonic improvement of every bin: at 17 kHz the folded fifth remains substantial at x2, and the folded eleventh remains at x4. Residual aliasing and FIR transition-band loss exist. Full frequency/amplitude sweeps, CPU benchmarking and host-rate matrix remain open.

## Reproduce

Run from repository root:

    python tools/reference/saturation_oversampling_reference.py
    g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_OVERSAMPLING_STANDALONE Source/Tests/SaturationOversamplingTests.cpp -o os-test
    ./os-test
    g++ -std=c++17 -O1 -g -fsanitize=address,undefined -DSYNTHCAT_OVERSAMPLING_STANDALONE Source/Tests/SaturationOversamplingTests.cpp -o os-san
    ./os-san

GCC 14.2.0: 70 checks, zero failures in each execution, no sanitizer diagnostics. Initial optimized build warned about runtime recursion bounds; compile-time depth cap removed the warning, and both tests were rerun. The unchanged Phase 5.1 core used locally has the same Git blob hash as the branch. Independent batch convolution reference supplies 24 selected samples (12 model/factor pairs, indices 111 and 383, 2e-12 absolute tolerance). Tests also cover impulse delay, DC unity, passband, selected folded bins, reset, block partition, invalid inputs and channel isolation. Three allocation tracking checks are registered in the JUCE runner, not executed locally. No whole-plugin build, Windows CI, actual deadline or listening result for this increment yet. Phase 5.1 Build #29 completed successfully; not evidence for 5.2.

Next: 5.3 controls/smoothing, then DC management/gain compensation and integration. Do not activate the raw kernel in the master chain.

Phase 5.7: optimized mirrored polyphase rings retain coefficients and delays; Build #42 regression passed. Expanded 864-case independent convolution and nonharmonic residual characterization added in tools/reference/saturation_alias_audit.py and saturation_alias_probe.cpp. See PHASE_5_RELEASE_GATE.md for scope and pending CI.
