# Phase 7.3f4 — distributed exact-target FIR bank activation

Local candidate based on Phase 7.3f3 archive. No GitHub writes, Actions or production integration.

## Design

New independent class `ThreeBandCrossoverDynamicFIRDistributed` leaves f3 intact. Same one-producer/one-consumer three-slot release/acquire protocol and same fixed FIR design, sample-rate/cutoff/partition domains, dry delay D+P and fade duration D. Prepare/reset/destruct quiescent; submit non-audio only. Bank acquired after current boundary rendering. For next two partitions, the first convolution builds correct overlap and its output is discarded, the second is exact; then output crossfade begins. Adds exactly 2P samples from the f3 adoption boundary to the start of fade, not audio latency. At reset retain adopted target even if warming; pending bank discarded. No arbitrary cutoff sweep guarantee (far-apart crossfade plateau remains). No stereo staggering yet.

Older spectral products p>=1 are available before the boundary. Accumulate in chunks of 16*(parts-1) complex bins per eight input samples, in partition/bin order for each live bank/channel. Add p=0 after new input FFT, then IFFT and overlap-add. Separate preallocated accumulator per slot/channel. Retire completed fade at boundary, render surviving bank only; adopt after rendering, then initialize tails. Ring needs only `parts` spectra rather than `parts+1` because no reconstruction of previous block's overlap. Zero overlap for a reused slot; do not read warming output. One extra partition of work compared with immediate fade, plus two partition control-response delay, traded for reduced peak load. Stereo boundaries still coincide. No host state/parameter/latency policy or production worker integration.

## Tests

GCC 14.2 C++17 strict warnings. Same 18 configurations (six rates and three partitions), long nonzero past and fixed FFT reference with adapted delayed fade schedule, two queued non-grid targets, finite input sanitation, complementary sum, settled reset, concurrent publisher stress (400 accepted). Optimized 3,087,964 checks, ASan/UBSan 3,031,840 checks, TSan 3,029,596 checks, allocation build 3,046,494 checks (counts vary with stress scheduling), maximum band error 3.33066907388e-16, tracked ordinary new/new[] zero inside process. No exhaustive allocation or race guarantee. Reference shares coefficient design and FFT, not independent FIR; prior SciPy fixed-filter audit remains applicable. Reset during warm/fade is not specifically exercised. See logs.

## Timing

ABBA isolated stereo crossover, 4 rates (44.1/48/96/192 kHz), 3 buffers (32/64/256), P=256, 200 warmup + 3000 timed callbacks per run, two runs per engine/configuration = 72,000 timed callbacks/engine. Requests roughly every 50 ms simulated audio, same-thread submission outside callback. Both accepted 2600/2600. Average the two runs within each configuration, then compare percentage deltas: p99 median reduction 40.7358%, 12/12 improved; 32-sample p99 median reduction 57.1222%; max median reduction 33.5389%, 11/12 improved; mean median increase 1.6411%; 45 vs 5 over-budget callbacks. At 192k/32: mean 7.0830 vs 6.7244%, p99 95.5473 vs 31.1304%, max average of two run maxima 247.8951 vs 112.8861%. Not hard real-time guarantee.

Second ABBA benchmark real concurrent producer, unpaced audio, saturated submit/retry workload: 48/192 kHz, 32/64/256, P=256, 36,000 timed callbacks/engine, 200 warmup per run. p99 median improvement 29.0468%, 6/6 improved; mean median reduction 2.0325%; max median reduction 21.4992%; 157 vs 8 over-budget callbacks. BUT different workloads: f3 2775 vs f4 1964 total accepted requests including warmup/pending, due to longer activation and scheduling. Thus not a matched-load speedup, only stress observations. At 192k/32 p99 112.6671 vs 35.9433% and max average 198.5484 vs 169.1826%. OS scheduling effects, isolated Linux engine, no integrated DAW performance. No exact guarantee on individual callback.

## Reproduction

```sh
set -e
mkdir -p logs-f4
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/ThreeBandDynamicFIRDistributedStandalone.cpp -o /tmp/f4-test
/tmp/f4-test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/ThreeBandDynamicFIRDistributedStandalone.cpp -o /tmp/f4-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/f4-san
g++ -std=c++17 -O1 -g -fsanitize=thread -fno-omit-frame-pointer -no-pie -pthread -I. tools/reference/ThreeBandDynamicFIRDistributedStandalone.cpp -o /tmp/f4-tsan
TSAN_OPTIONS=halt_on_error=1 /tmp/f4-tsan
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -DSYNTHCAT_TRACK_NEW -I. tools/reference/ThreeBandDynamicFIRDistributedStandalone.cpp -o /tmp/f4-alloc
/tmp/f4-alloc
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandDynamicFIRDistributedBenchmark.cpp -o /tmp/f4-bench
/tmp/f4-bench > logs-f4/benchmark.csv
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/ThreeBandDynamicFIRConcurrentBenchmark.cpp -o /tmp/f4-concurrent
/tmp/f4-concurrent > logs-f4/concurrent.csv
```

Next: evaluate fixed or staggered stereo scheduling with synchronized fade and bank ownership; test reset during warm/fade; design exact or bounded local FIR cutoff trajectories instead of far-bank morph; IIR phase-aligned dry/wet and bypass/PDC; production integration and full Linux/Windows/EBU/DAW listening and timing. No release claim.
