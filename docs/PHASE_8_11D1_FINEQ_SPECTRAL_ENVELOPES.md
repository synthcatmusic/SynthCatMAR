# Phase 8.11d1 — parametric spectral depth envelopes

Base f747588. DSP foundation only: optional Bell, Low Shelf and High Shelf envelopes on SpectralBandSettings. Default hard Region retains the existing legacy path. No new APVTS IDs, preset/state changes, graph mode or parameter mapping yet. No signed expansion, adaptive threshold/density/tilt changes, or channel placement changes. These are original attenuation-depth shapes, not a claim of Pro-Q mathematical equivalence.

Let x = Q log2(f/f0). Bell weight = 2^(-4x^2), half-depth at +/-1/(2Q) octaves. High Shelf = (1+tanh(ln(9)*x))/2; Low Shelf = 1-High Shelf. 10–90% transition width = 1/Q octave. At DC weights are respectively 0, 0, 1 for Bell, High Shelf, Low Shelf. Region retains old hard low/high boundaries. The nonnegative depth envelope multiplies the smoothed local spectral contrast goal before the existing temporal envelope; attenuation is bounded by the existing maxCutDb, combination is max attenuation, not summation. The independent parametric shape spans the representable bins; no legacy low/high truncation. Precompute masks at prepare, no new per-frame transcendental envelope evaluation or allocations. Both reference and optimized multi-dynamics paths use the mask. Deduplication now distinguishes envelopes. Existing staged scheduler, FFT and latency formula unchanged; parametric masks may increase per-frame work due to full-bin analysis. CPU budgets, staged parametric audio/RT allocation and host integration gates remain pending.

Local optimized GCC C++17 strict warnings and ASan/UBSan: 3341110 checks each, independent shape formula, 4 rates (44.1/48/96/192 kHz), all four FFT sizes and all three overlaps, mono/stereo, expected attenuation ratio, optimized/reference parity and distinct overlapping masks. Legacy staged engine comparison against exact pre-change header: same sample and attenuation FNV fingerprint 545053d7d03d43fa (48 kHz, three FFT sizes, both layouts, duplicated regions and external fallback). This is a local regression, not exhaustive bit-equivalence proof across hosts/compilers. Reproduction from root:
```
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/eq/fineq_spectral_envelope_test.cpp -o fineq_spectral_test
./fineq_spectral_test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I. tools/reference/eq/fineq_spectral_envelope_test.cpp -o fineq_spectral_san
./fineq_spectral_san
g++ -std=c++17 -O2 -I. tools/reference/eq/fineq_spectral_legacy_probe.cpp -o fineq_legacy_probe
./fineq_legacy_probe
```
Next d2: capacity/mapping design, append-only per-band spectral mode and independent legacy region preservation; staged signal validation and performance before UI. No Actions requested, no main merge, no release.
