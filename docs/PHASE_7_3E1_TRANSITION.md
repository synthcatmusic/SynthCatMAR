# Phase 7.3e1 — warm-anchor crossover transition (standalone reference candidate)

Base: f9d94470ef1054eaa691859b58d8b327da8c0dd0 (Phase 7.3d2, branch feature/phase-7). The two unchanged crossover dependency blob hashes were verified against 6822f83: FFT c61606a0ded738c8b796021a412c3814f7bdc655; FIR reference 7d9d47469ce534c4b0f35eda5dee473e7f5b47a1. The commit for 7.3d2 did not alter these files. This is a separate standalone prototype, not a production integration.

## Design

Two preprepared fixed-frequency crossover pairs A and B run continuously on the same mono input (one instance per channel). Low-pass and upper-low-pass responses have independent weights l and h. Both weights ramp linearly over round(.020*Fs) samples; identical targets do not restart ramps, mid-ramp changes begin from current value, finite targets clamp to [0,1], nonfinite pairs are rejected atomically. With low-pass outputs L_A/L_B, upper-low-pass outputs U_A/U_B, and aligned dry D, compute L=(1-l)L_A+l L_B, U=(1-h)U_A+h U_B, M=U-L, H=D-U. Exact simultaneous endpoint paths return the matching fixed engine's output unchanged. The additional dry history preserves the reconstruction identity. Fixed latency is round(.020*Fs)+P. Prepare may allocate; processing, reset and target setters are owned by one thread and use preallocated storage. The caller must provide valid, nonoverlapping buffers. No arbitrary live cutoff frequency design; an interpolation of responses is not a FIR designed at the interpolated cutoff. No host automation, GUI, production DSP registration or latency change.

## Validation

GCC 14.2.0, Debian Linux, C++17, strict warnings with -Werror. Optimized and ASan/UBSan: 1,717,333 checks each, max response-blend error 4.32431868091e-14, max reconstruction error 2.22044604925e-16, max independent direct FIR error 8.78463968235e-15. Full matrix of six sample rates and three partitions (18 configurations), random sample-vs-block equivalence, repeated/mid-ramp targets, clamping, atomic invalid-pair rejection, invalid prepare/block, reset, nonfinite input, both exact simultaneous endpoints. Direct FIR comparison at 44.1 kHz/P128 and 192 kHz/P512. Allocation-instrumented build: 1,717,352 checks, positive allocation control, zero tracked ordinary global new/new[] allocations in tested processing/target/reset regions; not all malloc/aligned allocations. Sanitizer output contained no reported diagnostics. No whole-plugin build, Windows/DAW, or EBU measurement rerun.

## Timing and decision

Stereo standalone crossover only, GCC -O3, 27 cases: 44.1/96/192 kHz, partitions 128/256/512 and callback sizes 32/64/256, 2,500 measured callbacks per case following 512 warm-ups; separate sequential fixed/transition runs. CSV contains mean, empirical 99th percentile and maximum elapsed callback time as percentage of nominal buffer duration (not OS-reported CPU load). Shared environment, no CPU isolation, no ABBA paired repeats; tail outliers include scheduler noise, so do not infer hard real-time certification or host performance. At 192 kHz/P128/32, p99 was 109.293%; at P512/32, 120.0426%; several maxima exceeded 100%. The dual warm-engine prototype is useful as a reference but is not accepted for production. Do not select a partition or host latency from these results alone.

Next: share forward FFT and input spectrum history between anchor filters; compare optimized output with the warm-anchor oracle; consider a bounded worker-prepared filter-bank swap, including overlap history reconstruction and sample-accurate transition, without allocation or unbounded work on the audio thread. Arbitrary cutoff policy, rapid retarget, pre-ringing/listening, full engine timing and host integration remain separate gates.

## Reproduction

From the package root (includes the two verified unchanged dependencies):

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandTransitionStandalone.cpp -o /tmp/transition
/tmp/transition
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_TRACK_NEW -I. tools/reference/ThreeBandTransitionStandalone.cpp -o /tmp/transition-alloc
/tmp/transition-alloc
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. tools/reference/ThreeBandTransitionStandalone.cpp -o /tmp/transition-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/transition-san
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandTransitionBenchmark.cpp -o /tmp/transition-bench
/tmp/transition-bench
```
