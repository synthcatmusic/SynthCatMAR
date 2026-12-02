# Phase 7.3f2 — crossover alternatives (local research)

Based on the cumulative 7.3f acoustic-audit archive; not integrated in production. No remote changes. Retain the existing linear-phase FIR for reference and investigate an alternative causal IIR, plus local four-anchor interpolation for FIR tuning.

## IIR low-latency prototype

`ThreeBandCrossoverMinimumPhase.h` is a stereo LR4 (24 dB/octave asymptotic slopes) three-way topology. The name describes the intended conventional IIR option, not a strictly minimum-phase transfer for every branch: phase compensation introduces all-pass sections. Each split cascades two second-order Butterworth responses, using topology-preserving state-variable sections (k=sqrt(2)). The lower branch passes through the summed upper LR4 split to phase-match the upper two branches. At static cutoffs the total is (LPlo+HPlo)*(LPhi+HPhi), a cascade of all-pass responses, not an exact dry null. Zero algorithmic sample latency, nonzero frequency-dependent group delay. No samples before a causal unit impulse, but phase rotation and post-onset ringing remain. With moving coefficients the system is time-varying, so the static flat-magnitude result cannot be claimed during modulation.

Supported rates 44.1–192 kHz; lower frequency 150–800 Hz and upper 1500–8000 Hz. Both g=tan(pi*f/Fs) targets ramp linearly over 20 ms, shared across channels. Repeated targets do not restart ramps; invalid updates are rejected. All state fixed-size, no heap use in core. One processing owner; no concurrent writes. Nonfinite audio input becomes zero; double band outputs remain finite for tested extreme float inputs; float conversion/clamping and host integration are not implemented. Reset clears states and snaps to latest target. No compressor or dry/wet or bypass integration: phase-compatible dry path and artifact-free mode changes are open design gates. No assertion about full-plugin zero latency.

## Evidence

GCC C++17 -O2 strict warnings/Werror: 2,298,668 checks, 96 static impulse cases (6 rates × 4 lower × 4 upper), 1.2M automated stereo frames, repeated rapid retargeting, invalid inputs, resets, extreme float inputs, exact identical-channel output for impulses. ASan/UBSan: 2,298,668 checks without diagnostics; global new/new[] monitor: 2,298,675 checks, positive allocation control, zero allocations in tracked regions (not exhaustive malloc/aligned allocation coverage). Optimized, instrumented and sanitizer static impulse dumps have identical SHA256. The automation test checks finite outputs and deterministic duplicate instances, not independent dynamic response or an exhaustive stability proof.

Independent SciPy SOS Butterworth reference: 3,094,560 static sample values, maximum absolute error 1.0632987545999839e-14. Static actual summed magnitude deviation <=3.3365730342744374e-13 dB on the sampled FFT grid; analytic reference <=9.10e-11 dB; low-pass cutoff gains -6.0206 dB, maximum amplitude deviation from 0.5 of 3.58e-14. At 48 kHz, 180/2500 Hz, maximum difference between summed impulse and dry delta 0.593414: explicitly not a dry null. No listening or performance benchmark yet.

## FIR tuning alternative

Offline four-neighbor cubic Lagrange interpolation of locally spaced, independently designed Blackman FIRs, same 20 ms half-length. Compare against freshly designed exact-target FIR response. 960 cases (6 rates × 8 base cutoffs × 4 spacings × 5 fractions), 65536-point FFT grid. Weights sum to one; negative weights may introduce overshoot. Ghost design anchors outside the user range are valid filter-design frequencies, not exposed controls. Maximum absolute linear-amplitude response errors:

| spacing | 2-anchor linear | 4-anchor cubic |
| --- | ---: | ---: |
| 5 Hz | 0.001343465 | 0.000021563 |
| 10 Hz | 0.005343457 | 0.000332354 |
| 20 Hz | 0.020940112 | 0.004649401 |
| 40 Hz | 0.077620897 | 0.046437333 |

10 Hz cubic reduces observed worst error by 93.78% vs 10 Hz linear; maximum gain over tested 10 Hz cubic response grid 1.000238707. This is a sampled offline study, not a guaranteed bound or a live FFT-bank implementation. It does not eliminate inherent linear-phase pre-ringing. Recommended next: on-demand local coefficient preparation outside the audio thread, bounded handoff with warm history and overlap, then transition CPU and acoustic validation. Do not equate widely spaced filter blends with a cutoff in Hz. Do not deploy four full independent engines without measuring deadline cost.

## Reproduction
From archive root:

```sh
set -e
mkdir -p logs-f2
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandMinimumPhaseStandalone.cpp -o /tmp/f2-opt
/tmp/f2-opt /tmp/f2-imp.bin
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_TRACK_NEW -I. tools/reference/ThreeBandMinimumPhaseStandalone.cpp -o /tmp/f2-alloc
/tmp/f2-alloc /tmp/f2-alloc.bin
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandMinimumPhaseStandalone.cpp -o /tmp/f2-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/f2-san /tmp/f2-san.bin
OPENBLAS_NUM_THREADS=1 python tools/reference/three_band_minimum_phase_check.py /tmp/f2-imp.bin logs-f2
OPENBLAS_NUM_THREADS=1 python tools/reference/three_band_cubic_anchor_study.py logs-f2
```

Next gate: independent time-varying IIR reference, integrated CPU/deadline measurements, FIR local bank publication and exact history, dry/wet and bypass/mode latency policy, DAW PDC, listening and full regression. No Actions, main merge, production VST3 build, EBU rerun or release claimed.
