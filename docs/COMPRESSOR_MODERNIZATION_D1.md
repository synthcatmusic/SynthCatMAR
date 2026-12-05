# MAR compressor modernization — increment D.1: sidechain filter core

Baseline 32d5125. Implemented independent stereo signed-key high-pass and low-pass filters (second-order Butterworth, nominal 12 dB/octave each) using a topology-preserving state-variable design. Initial settings: both disabled, HP 80 Hz, LP 12 kHz. Cutoff bounds 10 Hz to 0.45 Fs; prepare supports 8–384 kHz. Frequency smoothing in prewarped coefficient space and independent dry/wet enable ramps over 20 ms, warm states and exact finite-key bypass when both disabled (including signed zero). Nonfinite keys sanitized. No allocation, no lookahead, no added integer sample delay. Frequency-dependent phase shift/group delay is inherent to the filters. Steady-state response reference uses the bilinear Butterworth magnitude formula. Rapid retargeting tested for finite/bounded outputs and exact stereo swap symmetry, not a proof of click-free behavior for arbitrary input/automation. CPU overhead not benchmarked.

## Local verification

GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror: 6,412,803 checks passed, 0 failures. ASan/UBSan -O1 -g -fno-omit-frame-pointer -no-pie, leak detection and halt on UB: same 6,412,803 checks passed. Includes 90 sine response cases across six rates (absolute linear amplitude tolerance 0.009), channel isolation, exact bypass, signed zero, randomized retargets, reset, invalid input handling. The high count is predominantly per-sample assertions, not independent test cases. Verified exact Git blob hashes: core e1361b31498cd5d6187b6fc802b53004c07be484; test 9ceb6fb4a0d5c24cee680b7b46735aec2f9d90b0.

Reproduce from repository root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/CompressorSidechainFilterStandalone.cpp -o /tmp/sc-test
/tmp/sc-test
```

## D.2 integration gate — pending

Existing CompressorDetectorSource blends magnitudes, not signed waveforms. Do NOT filter the rectified composite: a high-pass after rectification would change its meaning. Insert per-source, per-channel filters before magnitude extraction and mono fold/max; preserve source weighting, local fallback for missing keys, valid silent keys, and disabled-path exact behavior. Maintain independent filter states across source changes and define warm-state / fallback handling. Expose appended automatable HP/LP enable and frequency parameters, default off for old projects; update count/version/state/preset regressions and host mapping. Verify actual compression response, pre/external/mono routing, source changes, bypass and allocation tracking before enabling in the plugin. Add compact sidechain controls and response preview. Measure CPU overhead; avoid unnecessary source reads/processing with filters disabled. Include standalone test in existing local reference suite/CI only when user authorizes later validation.

This commit is core + test + documentation only. No processor integration, APVTS changes, GUI changes or audible changes yet. No main merge, new release, standalone FineQ pin change or Actions requested. Commit uses [skip ci].
