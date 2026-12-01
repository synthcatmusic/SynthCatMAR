# Phase 7.3f — acoustic audit and integration decision (local)

## Scope and reproducibility

This audit uses the archived 7.3e4 staggered engine without changing its headers. Native C++ probe writes interleaved little-endian float64 L low/mid/high, R low/mid/high on this Linux x86_64 host; index CSV defines each record. Python reconstructs independent FIRs with SciPy `firwin` (Blackman, DC normalized), computes expected sample-dependent blends and frequency/impulse metrics. The large raw binary is intentionally not included; reproduce it with the commands below. No production code, GitHub or Actions changes. The previous performance CSV is archival evidence, not a fresh timing run.

```sh
set -e
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandAcousticProbe.cpp -o /tmp/f-probe
mkdir -p logs-f
/tmp/f-probe /tmp/f-impulses.bin > logs-f/impulses-index.csv
OPENBLAS_NUM_THREADS=1 python tools/reference/three_band_acoustic_check.py logs-f/impulses-index.csv /tmp/f-impulses.bin logs-f
OPENBLAS_NUM_THREADS=1 python tools/reference/three_band_anchor_spacing.py logs-f/anchor-spacing.csv
OPENBLAS_NUM_THREADS=1 python tools/reference/three_band_latency_study.py logs-f
```

## Actual engine verification

6 rates x 3 partitions x 2 anchor sets x 7 target cases = 252 impulse experiments (216 static, 36 time-varying, including retarget before the first ramp completes). 6,953,184 band sample values compared with independent FIRs; 3,421 scalar assertions. Max absolute oracle error 1.2212453270876722e-15, L/R discrepancy 1.1102230246251565e-16, summed reconstruction error 5.551115123125783e-17, static symmetry error 1.6653345369377348e-16. These are bounded-fixture results, not formal error bounds. Static phase check removes the declared delay before measuring imaginary residual. Dynamic cases have no single LTI frequency response; they are checked in time domain only.

## Spectral finding — do not expose anchor blend as cutoff in Hz

At 48 kHz/P256, 150/800 Hz anchors blended 50:50 yield ~594.36 Hz of response within -7 to -5 dB between the anchors. Upper 1500/8000 Hz anchors yield ~6444.40 Hz. At 25% blend the nominal linearly interpolated frequency of 312.5 Hz has approximately -12.04 dB, not -6 dB; at 75% it is ~-2.50 dB. At 50% the two broad plateaux prevent interpreting the blend as a unique cutoff. Even 2500/3500 Hz anchors yield a ~944 Hz plateau. Correct neutral reconstruction does not imply good isolation under unequal gain. The two-anchor engine remains a transition/reference prototype, not a continuous cutoff control.

Offline grid experiment: 6 rates x 8 base cutoffs x 9 spacings x 3 weights = 1296 configurations. Maximum absolute *linear-amplitude* complex response deviation from an independently designed target FIR: spacing 5 Hz 0.001343; 10 Hz 0.005344; 15 Hz 0.011918; 20 Hz 0.020940; 40 Hz 0.077625; 100 Hz 0.307022. 10 Hz is a possible provisional bound under a proposed 0.01 linear-amplitude error criterion, not a dB guarantee or exhaustive frequency-range proof. A huge preloaded FFT bank is undesirable; investigate on-demand quiescent/background preparation, bounded mailbox and warm overlap/history handoff. Large jumps may still transiently create plateaux and need an explicit policy. No asynchronous coefficient design, handoff, or arbitrary live cutoff has been implemented in this audit.

## Pre-ringing

Static linear-phase impulse responses are symmetric around D+P. At equal band gains, sum is a delayed delta to floating precision. At different gains, cancellation is incomplete; an isolated low band has near half of its own impulse energy before the centre, which is not an audibility metric. At 48 kHz / P256 / 180 & 2500 Hz, +6 dB low: pre-centre energy 0.334856% of total, max pre-centre sample -42.54 dBFS for a unit impulse; -6 dB mid: 1.157072%, -26.50 dBFS. Across tested static cases the latter reaches 3.6034% and -17.98 dBFS. This is static unequal gain, not the actual compressor's time-varying gain trajectory. Listening tests on kick, snare and music remain required; no claims of transparency or audibility threshold.

## Latency and callback partition policy

Keep D=round(.020*Fs) for the initial mastering-mode prototype. At 48 kHz, P=128/256/512 adds total crossover delays 22.667/25.333/30.667 ms. At 44.1 kHz P256 is 25.805 ms; at 192 kHz 21.333 ms. Offline alternative 5/10/15/20 ms half lengths at 48 kHz give 180 Hz LP amplitude 90%-10% widths 222.29/118.47/78.92/59.14 Hz. Shorter is not automatically better; this is a selectivity/latency trade-off, not a live implementation.

P256 is a reasonable **provisional** default based on previous local benchmark and latency balance. Exact combinatorial enumeration of every callback start phase: at P256 and B<=128 staggering prevents both channel FFT boundaries occurring in the same callback, whereas B256 contains two events regardless of phase. Event counts are not CPU timing. Previous 7.3e4 isolated benchmarks still have deadline misses and no full-plugin profiling. Do not select P dynamically based on host block size, because this changes reported latency; eventual selection must occur on prepare with host PDC verification. Account for crossover delay in total chain, including warm bypass, not only active multiband. At 48 kHz existing documented pre-phase7 latency 2376 samples plus 1216 samples of crossover would equal 3592 samples (74.83 ms) **before any other phase7 latency**; verify actual current chain before integration.

## Decision / next increment

- Retain 7.3e4 as local candidate, not production/default switch.
- Build a fixed-cutoff integrated three-band prototype (180/2500 Hz initially) with P256 and explicit latency alignment; do not pretend two-anchor interpolation is Hz automation. Alternatively solve bank publication/history synchronization first if arbitrary live cutoffs are required. No premature APVTS parameter ID for blend-as-frequency.
- Validate neutral/bypass, per-band gain and detector automation, history and reset, full-plugin CPU/allocations, DAW PDC/exports, official EBU rerun; compare listening material including transients and optionally minimum-phase alternatives. Only after these gates, decide integration and release.
