# Phase 7.3f5 — staggered dynamic FIR research candidate

Local increment based on the supplied 7.3f4 archive. No GitHub writes or workflow dispatch. The 7.3f4 implementation is unchanged. New prototype: `ThreeBandCrossoverDynamicFIRStaggered.h`.

Each channel owns a partition cursor, spectrum history cursor and distributed-tail cursor. Right starts with P/2 internal zero samples, without advancing the global dry delay or fade clock. L claims a ready bank at its boundary; each channel arms it only after its own boundary and renders two warm blocks. The shared sample-clock fade starts only when BOTH channels have correct overlap/output. At the final fade sample both are promoted together, retaining their partially accumulated new-bank tails; the old slot is released with release ordering. This keeps D=round(.020*Fs)+P samples of latency on both channels and adds P/2 samples to warmup versus 7.3f4 (2.667 ms at 48 kHz/P=256). The producer can queue one ready bank. No change to cutoff interpolation semantics: wide cutoff jumps still create intermediate response plateaus. Reset is QUIESCENT (producer and audio stopped), promotes a claimed bank, discards unclaimed requests and clears histories. Not a realtime/concurrent reset API.

## Validation (GCC 14.2.0, Debian, C++17)

- Optimized strict warnings: 5,134,415 checks, max oracle error 4.71844785466e-16, 400 concurrent bank submissions, 781,056 stress frames.
- ASan/UBSan: 4,935,503 checks, no diagnostics; TSan: 4,932,977 checks, no diagnostics. Stress count varies with scheduling.
- Instrumented ordinary global new/new[]: 5,489,617 checks, 0 tracked allocations during instrumented process regions; positive control. Not exhaustive malloc/aligned allocation tracking; reset itself not instrumented.
- Six rates 44.1..192 kHz, partitions 128/256/512, random stereo, independent fixed-bank FFT oracle, nonfinite inputs, queued transitions and exact fade schedule. Additional reset test in six states per configuration (108 cases), including pending, warmup and fade, compares output with appropriate fixed bank; tests acceptance of a subsequent request and identical input L/R.

## Benchmarks

ABBA: 12 configurations (four rates, three host buffers, P=256), 72,000 timed callbacks per engine, 2,600 accepted requests per engine; requests generated outside timing. Two repetitions averaged per configuration, then median of relative per-configuration changes. p99 improvement 13.29% for buffer=32, global p99 worsens 0.67%, improves in 5/12 cases; median mean cost rises 1.55%. Over-budget callbacks 21 -> 5. This is mixed evidence, not a general performance win.

Concurrent saturated producer benchmark: six configurations, 36,000 timed callbacks/engine; median p99 reduction 11.75%, improves 4/6; over-budget callbacks 10 -> 10. Accepted requests differ (1961 vs 1748); NOT matched load. Unpaced isolated shared Linux environment, OS scheduling noise; not a DAW deadline guarantee. Retain 7.3f4 as baseline, 7.3f5 as optional research candidate, pending repeated matched-load and full-chain evaluation. No integrated VST3, EBU, Windows or listening validation.

## Reproduction
From archive root:

```sh
src=tools/reference/ThreeBandDynamicFIRStaggeredStandalone.cpp
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -I. "$src" -o /tmp/f5test && /tmp/f5test
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -DSYNTHCAT_TRACK_NEW -I. "$src" -o /tmp/f5alloc && /tmp/f5alloc
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -pthread -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. "$src" -o /tmp/f5san && ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/f5san
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -pthread -fsanitize=thread -fno-omit-frame-pointer -no-pie -I. "$src" -o /tmp/f5tsan && TSAN_OPTIONS=halt_on_error=1 /tmp/f5tsan
for b in Benchmark ConcurrentBenchmark; do
  g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/ThreeBandDynamicFIRStaggered${b}.cpp -o /tmp/f5bench && /tmp/f5bench
done
```
