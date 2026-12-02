# Phase 7.1g3b — FFT permutation candidate and limiter history

Base d24b4bb30302790e8e880cf0e717157385cd86a5, preserving the existing lookahead optimization and its evidence. Original relevant sources have unchanged hashes relative to 7c8bcea. FFT prepare now stores the bit-reversed index table and analysis fuses windowing with permutation, retaining the existing radix-2 butterfly order, normalization, window definitions, overlap, smoothing and peak-hold semantics. Extra prepared storage up to 32768 size_t entries (256 KiB on x64). No FFT moved to the audio thread. Limiter history reader optionally reuses overlapping immutable completed bins; same-instance unmodified successful snapshot required. Full read stays default. Panel scratch snapshots opt in, with existing double-buffer failure handling. Writer, atomic stamps, routing flags, bin intervals, wet gain, guard and audio DSP unchanged. No parameters, latency or state change. FFT is a provisional candidate on the phase branch: preceding g3 report had adverse timing cases; these new paired results are encouraging but not sufficient to resolve that discrepancy or accept the optimization for release.

## Local verification and reproduction

Current container holds owner ZIP at 0b1f221, not the current full tree. Verified original AnalysisCore.h, AnalysisWorker.h, LimiterHistory.h, LimiterModule.h, LimiterPanel.cpp and relevant test blob hashes against base. Locally modified the two core headers; uploaded blob hashes verified. Processor forwarding edits against the current remote tree and GUI opt-in are not linked or executed in JUCE in this increment. Full plugin, editor rendering, strict EBU, Windows and host validation remain outstanding.

From a checkout containing the baseline:
```sh
tmp=$(mktemp -d)
mkdir "$tmp/baseline"
git show 7c8bceafe1ad251837fcce15736358893f92e583:Source/DSP/Analysis/AnalysisCore.h | sed 's/namespace synthcat::/namespace baseline::/g' > "$tmp/baseline/AnalysisCore.h"
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -I. -I"$tmp" tools/reference/AnalysisLimiterPerformancePair.cpp -o "$tmp/pair"
"$tmp/pair" --verify-only
"$tmp/pair" > paired.csv
```

GCC 14.2.0 Debian C++17: 3,097,872 FFT checks (includes successful prepare/analyse assertions), 4,344,129 cumulative deterministic assertions, exact numerical equality across six supported rates, six FFT sizes, four windows, silence/random/extreme/off-bin signals with NaN, infinity and signed zero. History full-vs-incremental exact fields, repeated reads, wrap, reset and rate changes. Concurrent writer reset stress passed (80,525 successful snapshots first run, 221,787 repeat; counts depend on scheduling). Separate ASan/UBSan -O1 -g no-pie with halt_on_error passed (240,945 successful snapshots); no reported diagnostics. Existing standalone AnalysisCoreTests 129/129 (independent DFT included), AnalysisWorkerTests 75/75, LimiterHistoryStandalone 7,181,725 checks, LimiterHistoryPlotStandalone 6,806 checks; zero failures. Not a complete concurrency proof or allocation audit.

## Paired timings

Two runs, six alternating pairs per size and history; first unrestricted, repeat pinned to logical CPU 2 (shared environment). FFT 524288 samples per timed batch, fixed random input, Hann at 48 kHz, five warmup FFTs; prepare excluded. Equal checksums. History read only (three new bins per update, 1000 updates at full capacity per batch); baseline full read versus opt-in incremental read of the same candidate core, not two different writer implementations. First run median paired FFT ratios (1024 to 32768): .9698/.9219/.8748/.8430/.8950/.8803; repeat .8749/.8812/.9588/.9808/.9159/.8920. History .3120/.3211; repeat median batch mean times 4.5496 us and 1.4739 us. One first-run history pair was substantially slower than baseline, consistent with noisy timings but cause unverified. These are isolated observational results, not native GUI/whole-plugin improvements or proof that deadline overruns are fixed. No reduction in FFT size, window resolution, plot refresh or guard accuracy. Need controlled full-plugin comparison and path/raster profiling in g4; retain or revert FFT candidate according to matched measurements. No Actions dispatch, PR, merge, release or version bump. Single [skip ci] commit.
