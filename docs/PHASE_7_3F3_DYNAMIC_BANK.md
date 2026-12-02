# Phase 7.3f3 — exact-target dynamic FIR bank and isolated IIR benchmark

Local research candidate based on the 7.3f2 archive. No GitHub writes, Actions, production VST3 integration or full regression.

## Implementation

`ThreeBandCrossoverDynamicFIR.h` implements stereo partitioned overlap-add FIR with exact Blackman coefficient design per requested cutoff. One non-audio producer builds spectra in one of three preallocated slots; temporary design storage is allocated on that producer. One audio consumer adopts ready slots only at partition boundaries. Lock-free atomic slot ownership (release/acquire); at most one waiting request; busy/invalid requests return false. The caller must coalesce/retry and must not invoke submit from the audio callback. No worker thread is started by the class. Prepare once, reset/destruct only with both owners quiescent. No concurrent producer calls.

One shared bank of filter spectra across stereo, independent input histories, one extra input partition per channel. When adopting a bank, reconstruct its previous block overlap from retained history, then render the current block. This avoids incorrect cold-start convolution. During a 20 ms output crossfade, both banks use the same history and share the same dry delay; retire the previous slot at the next block boundary. Latency D+P unchanged (20 ms FIR group delay plus partition delay). A reset retains the adopted target and discards any waiting bank. Supported rates 44.1–192 kHz, partitions 128/256/512, lower 150–800 Hz, upper 1500–8000 Hz. Stereo only; no host parameter, state or compressor integration.

The exact-target design fixes quantization and approximation at the **settled endpoint** (no anchor grid needed). A wide crossfade still blends distinct filters and can retain the previously observed temporary plateau; it is not an exact continuous cutoff sweep. It does not remove FIR pre-ringing. The fade avoids an abrupt coefficient replacement but does not prove inaudibility. Optimized staggered/distributed MAC code from 7.3e4 is not incorporated in this prototype; this is a correctness-first implementation with potentially expensive adoption boundaries. Do not deploy in production yet.

## Verification

18 configurations: six sample rates by three partitions, random stereo including nonfinite inputs, two non-grid target changes after long nonzero history (180/2500 -> 210/5600 -> 773.4/1523.7), queue backpressure, crossfade timing, exact dry reconstruction, reset. Reference: three continuously warm fixed-cutoff FFT engines, independent fade schedule; max absolute band error 2.22044604925e-16. This comparison shares the existing FIR design and FFT algorithm, not an independent FIR oracle; the prior 7.3f SciPy verification covers fixed filters. Concurrent stress: one producer publishes 400 banks while processing, checking finite outputs and complementary sum. Counts vary with scheduling. Optimized 2,339,164 checks; ASan/UBSan 2,341,468; TSan 2,332,252; no reported diagnostics in these runs. Audio new/new[] tracking: 2,341,470 checks, positive control, zero tracked allocations in deterministic processing and concurrent stress processing (not all malloc/aligned allocations or reset). No claim of exhaustive race or real-time certification.

## Benchmark

`logs-f3/benchmark.csv`: 12 configurations per engine (44.1/48/96/192 kHz, 32/64/256 sample callbacks, P=256), 3000 timed callbacks per configuration after 200 warmup callbacks. Update roughly every 50 ms of simulated audio. Non-audio submit timed separately, on the same thread outside callbacks; not a true concurrent CPU-contention benchmark. Each engine measured once in fixed order; OS scheduling outliers and machine-dependent timings apply. Three isolated crossovers, not complete plugin; staggered two-anchor mode is not acoustically equivalent to exact-target FIR. IIR has no FIR delay but phase rotation; no dry-null or dynamic flatness guarantee. IIR has markedly lower mean and p99. FIR dynamic saves work between fades but adoption incurs extra convolution; high-rate small-buffer deadline misses remain. A repeat with paired ABBA order and real worker contention is needed before choosing production timing policy.

## Reproduction

Run from archive root with GCC 14.2 C++17:

```sh
set -e
mkdir -p logs-f3
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/ThreeBandDynamicFIRStandalone.cpp -o /tmp/f3-test
/tmp/f3-test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/ThreeBandDynamicFIRStandalone.cpp -o /tmp/f3-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/f3-san
g++ -std=c++17 -O1 -g -fsanitize=thread -fno-omit-frame-pointer -no-pie -pthread -I. tools/reference/ThreeBandDynamicFIRStandalone.cpp -o /tmp/f3-tsan
TSAN_OPTIONS=halt_on_error=1 /tmp/f3-tsan
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -DSYNTHCAT_TRACK_NEW -I. tools/reference/ThreeBandDynamicFIRStandalone.cpp -o /tmp/f3-alloc
/tmp/f3-alloc
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandDynamicFIRBenchmark.cpp -o /tmp/f3-bench
/tmp/f3-bench > logs-f3/benchmark.csv
```

Next: distribute adoption/overlap computation over bounded work slices, restore stereo stagger scheduling and measure under concurrent producer load; independent time-varying IIR reference and modulation artifacts; continuous FIR cutoff path with bounded local interpolation (or explicitly distinguish morph from cutoff). Phase-aligned dry/wet for IIR, bypass and PDC mode policy before production. Full VST3/Windows/EBU and listening not done.
