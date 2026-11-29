# Harmonic saturation — Phase 5.1

Standalone, fixed, memoryless waveshapers; not yet connected to the plugin signal path. No new parameters, latency, UI or state format. Version stays 0.4.0 until Phase 5 consolidation. No analog circuit accuracy claim.

## Mathematical specification
Let x be a finite input sample, clamped to [-32,32]. NaN/Inf become zero; magnitude below 1e-30 maps to zero to suppress denormal tails. All valid models have f(0)=0 and theoretical small-signal slope 1.

| Model | Transfer | Character |
|---|---|---|
| Tube | tanh(x)/(1+0.35 tanh(x)) | Asymmetric biased tanh, zero-offset and unity-slope normalized; even and odd harmonics |
| Tape | atan(x) | Symmetric gradual compression; odd harmonics |
| Transformer | 0.65 x/sqrt(1+4x²) + 0.35 x/sqrt(1+x²/4) | Symmetric mixture of soft knees, odd harmonics |
| Clean | x/(1+x⁴)^(1/4) | Symmetric flatter response at low levels, steeper knee |

Tube uses a numerically stable addition-identity form instead of subtracting nearly equal tanh values. Tape and Transformer are static models, not magnetic hysteresis, head response or frequency-dependent transformer simulations. Clean is not a brickwall limiter. Invalid model returns sanitized/clamped dry input. The float block kernel is in-place; caller owns a valid contiguous writable buffer and must avoid concurrent writes to it. No mutable global state. No allocation, locks, I/O or internal buffering in source; libc math timing and full-plugin realtime behavior are not proven.

## Reference analysis
Python/NumPy vector evaluation (Tube uses the direct biased-tanh form) and FFT vs C++ samplewise evaluation and direct DFT. One coherent sine period of 4096 samples, input amplitudes 0.25, 1, 2. Compare signed DC mean, fundamental peak amplitude and H2–H9 amplitude ratios to H1. Absolute linear tolerance 2e-12; not a dB tolerance. THD here is partial sqrt(sum(H2..H9 squared))/H1, excludes DC and higher harmonics. No aliasing, frequency-dependent behavior, or listening claim from this fixture.

| Model | Amplitude | DC | H2 dBc | H3 dBc | Partial THD % |
|---|---:|---:|---:|---:|---:|
| Tube | 0.25 | -0.010664523 | -27.388 | -49.645 | 4.284584 |
| Tube | 1 | -0.122703899 | -18.035 | -26.018 | 13.590405 |
| Tube | 2 | -0.249709450 | -17.619 | -16.579 | 20.648862 |
| Tape | 0.25 | 0 | absent | -45.931 | 0.505187 |
| Tape | 1 | 0 | absent | -24.853 | 5.749781 |
| Tape | 2 | 0 | absent | -17.902 | 13.088665 |
| Transformer | 0.25 | ~0 | absent | -34.860 | 1.808693 |
| Transformer | 1 | 0 | absent | -19.878 | 10.472069 |
| Transformer | 2 | ~0 | absent | -16.244 | 16.444365 |
| Clean | 0.25 | 0 | absent | -70.326 | 0.031058 |
| Clean | 1 | 0 | absent | -25.399 | 5.398114 |
| Clean | 2 | 0 | absent | -14.219 | 19.906422 |

Symmetric curves have no even harmonics for an ideal symmetric sine; numerical residuals are not physical signals. Tube DC is intentionally exposed, must be addressed before active integration. Some outputs can exceed full scale. No hidden normalization or peak ceiling.

## Reproduce
From repository root, NumPy 2.3.5 used for fixtures:
```sh
python tools/reference/saturation_reference.py
python tools/reference/saturation_reference.py --header > Source/Tests/SaturationGolden.h
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -DSYNTHCAT_SATURATION_STANDALONE Source/Tests/SaturationCoreTests.cpp -o saturation-tests
./saturation-tests
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -DSYNTHCAT_SATURATION_STANDALONE Source/Tests/SaturationCoreTests.cpp -o saturation-san
./saturation-san
```
GCC 14.2.0: 16559 checks, zero failures in each run, no sanitizer diagnostics observed. 16384 checks are four monotonicity/bounds sweeps; 120 checks are DC/fundamental/ratios for 12 cases. Remaining checks cover parity, tiny/huge/invalid inputs, partitions, empty buffers, invalid selector and pairwise distinction. A first distinctness test at only x=1 failed because two different curves nearly intersect there; the revised criterion samples x=1 and x=-2 and all pairs pass. Source/golden hashes match the locally tested files. The existing JUCE runner adds four allocation-tracking checks, pending CI; standalone mode does not instrument allocation. No measured realtime deadline or full plugin build locally.

## Next steps
5.2 oversampling x2/x4/x8 and measured alias rejection, passband, impulse/latency; 5.3 controls and smoothing; 5.4 DC management and gain compensation; 5.5 integration and latency-aligned mix/bypass; 5.6 UI; 5.7 complete validation and listening. Do not expose raw saturation or imply ceiling safety before these are implemented. Main stays unchanged during Phase 5.

Phase 5.2 implements a standalone cascaded FIR oversampling core; see [SATURATION_OVERSAMPLING.md](SATURATION_OVERSAMPLING.md). Phase 5.1 Build #29 passed: https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46296847898. The preceding local validation text is historical.
