# Phase 7.2b — transient shaper block adapter

Base dde71ee50f19562a6fb1bb3d65c557504658f3f7. Keep scalar DSP unchanged (TransientShaperCore blob 3163147c002939bc9823cb1f31c6d28619404a7e). Single-owner fixed-storage planar block adapter, mono duplicates input into the linked detector and writes only the mono channel, stereo processes two distinct channels. Valid prepare requires finite rate in 8–384 kHz, channels 1 or 2. Reject invalid prepare by disabling adapter and clearing its gain range; subsequent valid prepare resets core. Block sizes 0–2048; empty and rejected process calls do not advance detector or modify buffers or the last gain range. Caller must provide nonoverlapping, sufficiently long buffers; exact pointer aliases rejected but partial overlaps not checked. Control updates are applied at caller-provided boundaries with the unchanged scalar ramps. Last nonempty block min/max applied internal dB gain, reset to zero on reset/prepare; single-owner getter only, not thread-safe GUI telemetry or post-bypass levels. Zero algorithmic latency, no heap storage; host integration, segmentation, wet/dry, warm bypass, state, telemetry publication and GUI pending.

## Verification

Debian GCC 14.2 C++17 -O2 strict warnings: 1,048,816 checks passed; -O1 ASan/UBSan no-pie with halt_on_error same count, no diagnostics. Exact bitwise output against scalar reference, 32768 frames at each of eight rates and two channel counts, randomized partitions at fixed automation event positions, repeated targets, reset during processing, NaN/infinity/extreme/denormal/signed-zero inputs, untouched second buffer in mono, min/max actual gain range, lifecycle and rejected/empty calls. Allocation-instrumented build 1,048,833 checks, zero tracked allocations during process/control/reset; positive control detects malloc and ordinary operator new. Linker wrappers do not instrument every allocation in dynamically linked libraries or all aligned/nothrow new variants; scoped result, not a universal allocation or hard realtime guarantee. Reran existing unchanged 7.2a local test executable: 3,684,812 checks; independent Python oracle 196,608 comparisons, max gain dB error 8.18345391451e-13, both output channels numerically exact on fixture. Verified source blobs against local files. No whole-plugin/EBU build or native Windows tests in this increment, production chain not changed.

## Isolated performance

24 scenarios, 72 runs (three per case), mono/stereo, 48/96/192 kHz, 128/512 samples, neutral or active with alternating attack settings every 64 blocks. Fixed random input, 200 warmup blocks, 524288 measured frames per run, same shared machine pinned to logical CPU 0, -O2, includes buffer copies, control updates and checksum accumulation. Checksums identical across repeats within each case. Active per-case median 24.732–29.099 ns/frame; stereo 128 at 48/96/192 kHz respectively 26.354/27.197/25.973 ns/frame, corresponding to 0.1265/0.2611/0.4987% of available block period by average elapsed time. Maximum individual average budget fraction across all runs 0.6410%. These are aggregate throughput measurements, not deadline or p95/p99 callback measurements, not whole-plugin or DAW CPU. No comparison to commercial plugins or guarantee on other machines.

Reproduce from repository root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/TransientShaperBlockStandalone.cpp -o /tmp/transient-block
/tmp/transient-block
/tmp/transient-block --benchmark > transient-block-benchmark.csv
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_WRAP_ALLOC -I. tools/reference/TransientShaperBlockStandalone.cpp -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc -o /tmp/transient-block-alloc
/tmp/transient-block-alloc
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. tools/reference/TransientShaperBlockStandalone.cpp -o /tmp/transient-block-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/transient-block-san
```

Next 7.2c: module integration, parameter contract, wet/dry and chain bypass/state migration, host tests. No existing parameters, state, routing, workflows, version, PR, release or main merge changed. Single [skip ci] commit on feature/phase-7.
