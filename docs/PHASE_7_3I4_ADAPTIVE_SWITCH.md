# Phase 7.3i4 — Adaptive switching (isolated experiment)

Base: 7.3i3 cumulative overlay, including 7.3i2 UI refinement. No existing plugin code modified. The new header is not referenced by the plugin. No change to production latency, APVTS, host contracts, GitHub or UI.

## Design
Single-owner preallocated mixer, already latency-aligned stereo inputs. Four policies: linear 5 ms control; 5 ms with gain capped at +3 dB; +6 dB; +3 dB with quiet gate (-50 dBFS RMS, wait <=15 ms). 2 ms exponential energy/covariance estimator, shared gain between channels. For negative covariance, target uncorrelated mixture power U = (1-w)^2 Ea + w^2 Eb, estimated mixture power V = max(0,U+2w(1-w)C). Gain sqrt((U+1e-12)/(V+1e-12)) clamped to [1,cap]. No correction for positive covariance or endpoints. Estimate is warm at endpoints; floor 1e-30 avoids decay into subnormal region. Nonfinite inputs zeroed, finite inputs clamped to +/-1e6. Reset and prepare single owner only. Zero additional sample delay; quiet policy delays control response, not audio. Exact opposition remains unfixable by multiplication, and time-dependent gain can modulate sound; no claim of transparent crossfade. Identical current samples may receive correction based on earlier anticorrelation, not necessarily identity unless history is coherent. Reversal takes a fresh 5 ms ramp; quiet pending requests can be cancelled.

## Validation
GCC 14.2.0, strict C++17 -O3, no fast-math. 10,231,649 checks in 24 configurations (six rates x four policies); 1,200,000 randomized input frames, determinism, endpoint equality, bounded gain and output, mono equality when input frames actually identical, silence, timeout, reset/reversal, exact-opposition near-null, coherent identity and invalid inputs. ASan/UBSan same checks; ordinary new/new[] tracking 10,231,674 checks incl positive control, no allocations in tracked regions. No threading integration tested. Probe rebuilt from previous overlay using full source root, four routing/history headers compared byte-for-byte to overlay. Independent NumPy/SciPy lfilter oracle of EMA and vectorized scheduling: 36 real engine probe records, two directions, four policies, 288 rows, 37,134,720 output values compared, 1,896 Python assertions. Max sample error 4.43048375764e-14, gain error 2.18269846641e-13, weight error 2.48134846004e-14. First Python run failed because identical input channels to the stereo engine were assumed to yield bit-identical endpoints; corrected assertion to check stereo difference bounded by twice endpoint differences (shared gain <=2). C++ exact identical input equality remains checked. No relaxation to independent numeric oracle tolerance. Existing audio generation uses fixed cuts 180/2500 Hz, neutral ratio 1 or active 4:1 at -24 dB, tone/noise/attack-decay, six rates. One fixed request time per record. Hilbert envelope diagnostic not a listening result.

Worst critical neutral-tone envelope dB: linear -86.4075; +3 -79.7465; +6 -64.6511; quiet3 -80.7936. Median RMS envelope dB respectively -4.7710, -3.2430, -2.6747, -3.2430. Active-tone worst envelope dB respectively -73.0104, -66.0660, -70.0204, -70.5063. Quiet policy times out in all 72 direction/signal/rate scenarios; control response ~20 ms worst including ramp. Peak relative to maximum of either endpoint over full analysis interval 0 dB worst in all tested policies; pointwise excess over max(abs(A),abs(B)) nevertheless up to 0.06875 (+3), 0.07710 (+6) and 0.02332 (quiet3) in linear sample units; not guaranteed peak-safe. No perceptual or stereo image evaluation beyond shared scalar and identical-channel tests. Compare previous WOLA result only as historical separate study, not a head-to-head measurement under equal latency.

## Benchmark
Mixer only, synthetic fixed opposed signals, repeated reversal per callback, 2,000 measured callbacks per case +100 warmup, 24 cases, single sequential run. At B256, +6dB mean cost 0.07375%, 0.14318%, 0.29465% of callback budget at 48/96/192k. No deadline misses in 48,000 measured callbacks. Quiet policy frequently cancels pending requests before starting, so not comparable workload; do not conclude it is faster during transitions. No hard realtime guarantee or full plugin benchmark.

## Decision
Do not replace 7.3i2 linear live switch or make it default. Neither bounded compensation nor quiet gating solves exact cancellation; WOLA reduces measured nulls but incurs delay and modulation. Keep these isolated research options. Next: final audit of current candidate, consider retaining live switch explicitly experimental, perform listening and Windows/DAW validation, rather than continue unbounded prototype iterations. No new full JUCE/EBU run; previous logs are historical.

## Reproduction
Apply previous cumulative patch sequence from README (f9d9447), then phase-7.3i3-experimental.patch, then phase-7.3i4-experimental.patch. From full source root:

```
g++ -std=c++17 -O3 -Wall -Wextra -Werror -I. tools/reference/ThreeBandPhaseSwitchProbe.cpp -o /tmp/sc-probe
g++ -std=c++17 -O3 -Wall -Wextra -Werror -I. tools/reference/ThreeBandAdaptivePhaseStandalone.cpp -o /tmp/sc-adaptive
/tmp/sc-adaptive
python tools/reference/three_band_adaptive_phase_study.py /tmp/sc-probe /tmp/sc-adaptive /tmp/sc-adaptive.csv
/tmp/sc-adaptive --bench
```
Repeat with -DSYNTHCAT_TRACK_NEW or -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer. Original logs retained. No CI actions used.
