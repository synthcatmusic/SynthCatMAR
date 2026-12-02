# Phase 7.3h3 — Multiband performance

Local experimental candidate, not a release. No remote writes or GitHub Actions. Apply exactly one patch: incremental against 7.3h2 or cumulative against f9d94470ef1054eaa691859b58d8b327da8c0dd0. The overlay contains changed files, not a full checkout. Both patches were applied against their corresponding local changed-file baseline and reproduced the candidate tree. The baseline runner blobs match f9d9447 (Main.cpp e8b653f804e2b395c901a1d137fe4453068fdc73; PluginBenchmark.cpp 89a44fe989c918ffe1de86186c5811b71f5b2dbe).

## Implementation

- ThreeBandHistory::read adds opt-in reuse of the overlap with a successful, unmodified snapshot from the same history instance. The reader owns its snapshot. The writer publishes monotonically increasing sequence numbers, stamps each slot and guards lifecycle operations with its existing epoch; no new writer locks or retry loops. A failed read clears count. Reset/prepare do not rewind sequence numbers. A foreign or modified snapshot must not be passed with reuse enabled.
- The GUI reuses overlapping dB values by absolute sequence index, builds paths only after fresh history or resize, and repaints meter/history rectangles only when data or live state changes. Status and crossover regions continue to repaint on each refresh. Path allocation is on the GUI thread only. Snapshot semantics and the 500 ms stale timeout are retained.
- Routing caches curve input settings and bounded makeup dB per band, preserving ramps, retargeting and detector/link updates. IIR caches cutoff targets (invalidated on prepare), and the delay ring uses conditional wrap instead of division. No change to parameters, latency, mode selection or exported Solo/Mute behavior. No bypass optimization that would discard warm compressor state.

## Evidence

Linux Release / GCC 14.2 / JUCE 8.0.8 / CMake Ninja. Conventional OFF VST3 compiled and linked. Both experimental modes exercised by explicit processor constructors in the tests and benchmark, not new IIR/FIR wrapper builds.

Full test runner with official EBU corpus and --fail-on-skip: 157 subtests, 26947 checks passed, 0 failed, 0 skipped. 64/64 WAVs and 118 EBU comparisons, no numerical failures, missing or invalid required files. The added snapshot regression compares reused and full reads through ring wrap, skipped updates, reset, rate change and >512-bin gaps. The existing editor tests exercise APVTS, history and resizing. Compiler warnings remain; not a new whole-plugin sanitizer run.

Standalone replay compiled separately against 7.3h2 and 7.3h3 with identical compiler flags; deterministic audio and telemetry hashes match in all 24 combinations (six sample rates, both modes, mono/stereo; total 1,518,000 frames per version). Includes repeated and changed dynamics, mix, cutoff, detector and bypass targets, one nonfinite attack target, and reset. Hash equivalence is not a formal proof or a sample-by-sample binary dump.

Incremental history standalone concurrent fixture: two reader threads and one writer, 4000 publications, rate changes and resets; every successful snapshot checked against its sequence. Optimized, ASan/UBSan, and TSan runs passed. Counts of successful reads vary with scheduling.

## Full processor + editor benchmark

Same benchmark source compiled against 7.3h2 before optimization and candidate after optimization. Four sequential runs A/B/B/A, alternating order (forward/reverse/forward/reverse), using Xvfb. No builds running during timed benchmark runs. Ten cases: both IIR/FIR, 48 kHz/32 closed or visible (bypassed and active); three active instances at 48 kHz/64; one at 96 kHz/64 with 1400x800 editor. Existing saturation, compressor and limiter active. Fixed parameters, stereo periodic test tone, fully populated 5.12s history before warmup. One second measured per case, 0.5s paced warmup, manual refresh and component snapshots at 30 Hz (not desktop compositor or DAW); audio processors serial on one audio thread. 27,000 callbacks and 480 frames per version. All runs returned 0 and live history/image/finite checks passed. Each case statistic averaged across the two runs, then median percentage change across applicable cases. Deadline miss counts summed across runs.

- Audio service mean median reduction 2.51% (7/10); audio service p95 median reduction 7.20% (8/10); service over-budget 82 -> 72; completion including wake-up delay over-budget 352 -> 306. Not p99 measurements. Timing sensitive to OS scheduler and shared environment.
- Complete frame mean median reduction 1.84% (5/8), with 0 -> 1 over-budget frames. Refresh mean median cost increased 72.41% (only 1/8 improved) because path preparation is now included in refresh. No broad GUI improvement demonstrated. FIR visible and FIR 96k audio results worsened; no claim of general real-time safety. Evaluate lazy path build and clip-aware draw before production, then compare again with longer measurements, automated controls, 192k and actual host/compositor.

## Isolated history benchmark

Same process A/B/B/A, single reader/writer sequential, each read follows three new 10ms bins with a full ring. Validates every returned bin outside the timed interval. 6000 reads per run. Both full-read medians 1.282us; both incremental medians 0.190us (85.18% reduction). This isolates read cost; it does not measure total refresh or rendering cost. Mean/p95 show run-to-run variance. No guarantee of same improvement on Windows.

## Reproduction

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSYNTHCAT_JUCE_DIR=/path/to/JUCE -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=OFF
cmake --build build --target SynthCatTests SynthCatMasteringToolkit_VST3 --parallel 3
SYNTHCAT_EBU_TEST_DIR=/path/to/ebu-wavs xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --benchmark-multiband
xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --benchmark-multiband-reverse
g++ -std=c++17 -O2 -Wall -Wextra -Werror -pthread -I . tools/reference/ThreeBandHistoryIncrementalStandalone.cpp -o /tmp/history
/tmp/history
/tmp/history --benchmark
g++ -std=c++17 -O2 -Wall -Wextra -Werror -I . tools/reference/ThreeBandOptimizationReplay.cpp -o /tmp/replay
/tmp/replay
```

To reproduce A/B, add only the benchmark runner changes to a 7.3h2 checkout and compile before applying performance changes. Compile replay against each source tree with the same flags and compare CSVs. For concurrent sanitizers use `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer` or `-fsanitize=thread -fno-pie -no-pie` instead of `-O2`. No Windows builds, host tests, PDC tests or listening tests performed here. Phase selector and adjustable FIR controls remain pending.
