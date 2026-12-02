# Phase 7.3e2 — shared FFT and spectrum history (local candidate)

Base: local 7.3e1 transition reference, not yet integrated or committed. This package also carries the 7.3e1 sources and logs. Fixed FFT and FIR reference headers match the GitHub blobs c61606a0ded738c8b796021a412c3814f7bdc655 and 7d9d47469ce534c4b0f35eda5dee473e7f5b47a1 respectively. No change to production source, APVTS, host latency or main. Single processing owner, quiescent prepare; callers own valid nonoverlapping buffers. No arbitrary live cutoff design: independent blend weights interpolate two prepared anchor pairs.

## Design
One forward complex FFT, one input spectrum history and one dry ring per channel replace the duplicated engines. Two complex inverse FFTs remain: each packs the two real FIR lowpass responses for one anchor pair. Both accumulators retain the original partition ordering, and the same output arithmetic/20 ms ramps as 7.3e1. Input sanitization, delay round(0.020*Fs)+P, reset, invalid input handling and warm endpoints retain the reference semantics. Shared spectral history storage is halved; this does not imply halving total memory or CPU.

## Validation
GCC 14.2.0, C++17, Linux x86_64 AMD EPYC 9V74, optimized strict warnings/Werror: 2,231,191 checks. The complete same suite under ASan/UBSan passes with no reported diagnostics. Allocation-instrumented suite: 2,231,210 checks, positive allocation control, zero tracked ordinary new/new[] calls in the monitored regions. Not exhaustive malloc/aligned allocation coverage. Six rates (44.1/48/88.2/96/176.4/192 kHz), three partitions (128/256/512), 18 single-channel engine configurations. Random block versus single-sample calls and numerical equality to 7.3e1 per tested sample (double ==, not a bytewise signed-zero comparison). Includes invalid calls, nonfinite input, target retargeting, endpoint and reset checks. Independent direct convolution at 44.1 kHz/P128 and 192 kHz/P512: max absolute FIR error 8.78463968235e-15, blend error 4.32431868091e-14, reconstruction error 2.22044604925e-16 on bounded test signals. No universal error bound.

## Paired performance benchmark
Two channels, 3 rates x 3 partitions x 3 callback sizes = 27 configurations. ABBA execution ordering, 2500 timed callbacks per run, 5000 per architecture/configuration, 135000 per architecture. Same seeded inputs/automation. 512 warmup callbacks per run. Timings are wall clock callback service time as percent of buffer duration, including scheduler interference. Shared architecture mean improved in 27/27 configurations (15.10–35.15%, median 29.96%), p99 improved in 23/27. Over-budget callbacks fell from 551 to 214 (61.16% reduction), but this is not a real-time guarantee, and 192 kHz/P512/B32 still exceeded budget at p99 (117.351%). Raw CSV included. These are isolated crossover timings, not full-plugin or Windows DAW timings. No claim that all over-budget observations were caused by DSP.

## Reproduction
From package root:

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandSharedStandalone.cpp -o /tmp/shared-opt
/tmp/shared-opt
g++ -std=c++17 -O2 -DSYNTHCAT_TRACK_NEW -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandSharedStandalone.cpp -o /tmp/shared-alloc
/tmp/shared-alloc
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandSharedStandalone.cpp -o /tmp/shared-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/shared-san
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandSharedBenchmark.cpp -o /tmp/shared-bench
/tmp/shared-bench > benchmark.csv
```

Next: investigate partition-boundary service time separately (stagger stereo work or nonuniform partition scheduling with constant latency; verify all overlap and reconstruction invariants). Assess pre-ringing and cutoff interpolation response before host integration. No full plugin regression, EBU rerun, Windows, or Actions performed.
