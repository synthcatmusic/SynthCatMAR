# Phase 7.4 — audit, local candidate (not a release)

## Base and scope
Based on the 7.3i4 archive with UI refinement. Compared all 23 archive overlay files found in the recovered build tree byte-for-byte; all matched. Isolated research sources not present in the original build tree remain in the archive and are not linked to the plugin. Build remains SELECTABLE, JUCE 8.0.8, GCC 14.2, Debian Linux Release. This is a focused audit increment, not a proof of absence of bugs. No GitHub writes, Actions or Windows compilation. Existing CMake default OFF and version 0.6.0 remain unchanged.

## Reproduced defect and correction
APVTS replaceState connects child trees using ID and converts `var` to float. A test of malformed state reproduced six failures (log repro-tests.log; that baseline run was stopped by execution timeout after the defect was reproduced): malformed bypass became 0, mix NaN, phase `1junk` became 1, overflow latency policy became 1, duplicate ratio became 40 rather than 3.25, and wrong-type duplicate ID remained. Before APVTS replacement, retain the first PARAM child of each known parameter ID, remove duplicates and wrong-type children sharing known IDs, populate missing defaults, validate nonempty trimmed numeric fields of at most 128 characters with classic-locale stream and full consumption, default nonfinite/unparseable values, clamp finite out-of-range values. Unknown IDs preserved for best-effort loading. Valid in-range values retained in original representation. State restore is not a real-time callback; no new work in processBlock. IDs, state version and defaults unchanged. New 12-check regression passed on both corrected suite runs. Other malformed state forms are not exhaustively fuzzed. Duplicate policy is first PARAM by type, even if its value is malformed (then default); not first numerically valid value. Range clamp is deliberate for finite numeric input.

## Validation
SELECTABLE VST3 and SynthCatTests linked successfully. Both corrected runs: 163 subtests, 28,150 checks passed, 0 failures, 0 skips, exit 0. EBU fixture: 64/64 official WAVs required by harness, 118 comparisons, 0 numerical failures, 0 missing, 0 invalid. EBU validation is for the metering harness, not certification of the entire plugin. Existing compiler warnings remain. Standalone dual engine ASan/UBSan: 7,015,728 checks / 24 configs / 1.2M dynamic frames; max ramp oracle difference 5.96046e-08. Ordinary new/new[] tracker: 7,015,753 checks incl positive control, no detected allocations in monitored regions. TSan history reader/writer: 4000 publications, 174519 verified incremental snapshots, two readers, no diagnostics. Sanitizer scope is isolated cores, not full JUCE. Quiescent prepare/release/reset of the processing owner remains required.

## Full processor performance
New test-only runner `--benchmark-phase-audit` and `--benchmark-phase-audit-reverse`. Same selectable parameter layout, IIR/FIR minimum latency vs dual with fixed latency, active saturation/compressor/limiter/multiband; editor 880x560, 4096 analysis FFT, approximately 5.3s prefill, 0.5s warmup, 1s paced measurement per case. Live phase requested from message thread every six frames (~200ms), not from timed audio section. Software editor snapshots, not hardware accelerated DAW UI. Two orderings, 12 cases each, 40,500 callbacks and 720 frames total. Figures below average the per-run means or p95 as indicated, not a pooled percentile. Scheduling and machine variability are substantial; no hard real-time guarantee.

| Fs / block / instances | IIR mean budget % | FIR | Dual | Dual mean of p95 budget % |
|---|---:|---:|---:|---:|
| 48000 / 32 / 1 |15.08|15.84|16.86|21.40|
| 48000 / 64 / 3 |44.28|45.79|52.27|73.23|
| 96000 / 64 / 1 |27.30|29.34|34.14|46.68|
| 192000 / 64 / 1 |60.04|57.09|74.17|105.89|

Service budget misses IIR/FIR/dual: 261/78/368 out of 13,500 each. Completion deadline misses including scheduling delay: 1088/356/2250. All rows finite output and valid images, no frame budget misses or analysis drops. Forward exit 0; reverse exit 1 because three-instance dual history liveness failed (one row flag 0); keep raw failure, no relaxation after measurement. The live phase request resets history and the benchmark requires every measured frame to report live data, so transient empty bins are a plausible explanation, not confirmed by the aggregate data. Need event-correlated diagnostic and explicit recovery assertion. Do not claim benchmark passed overall. At 192k/B64 dual is not recommended. Both engines warm continuously even during bypass. Minimum Latency remains default. No changes to crossover acoustics, renderer or phase policy in this audit.

## Remaining issues / release gates
- Diagnose history liveness loss, distinguish expected reset gap from persistent failure; consider separate warm histories or explicit transition marker. Recheck benchmark with per-frame diagnostics and user-visible UI behavior.
- Acoustic cancellation in live crossfade and IIR raw bypass; FIR fixed cuts 180/2500 vs adjustable IIR; no listening validation. Experimental research mixes not integrated.
- Sample-rate support of multiband is 44.1–192 kHz; outside supported range prepare fails and module passes through. UI does not distinguish unprepared vs unavailable. Test and document or extend support before release. No claim that all host rates are supported.
- Windows x64 build and real FL Studio/REAPER PDC, session recall, parameter enumeration, switching and bypass tests; validate host reprepare semantics and plugin identity on upgrade. Existing factory default is OFF and binary version is still 0.6.0; explicitly select SELECTABLE for candidate build, plan version and distribution separately. No release yet.
- Full plugin sanitization, exhaustive state fuzzing, Windows performance and broader GUI tests remain unperformed. Do not merge main before explicit approval.

## Reproduce
Apply existing patches in documented order from f9d9447, including isolated research patches if wanted, then phase-7.4-audit.patch. Incremental audit patch verified against exact four pre-audit files; resulting four files match compiled sources byte-for-byte. The archive is a changed-file overlay, not a full checkout. Configure with `-DSYNTHCAT_EXPERIMENTAL_MULTIBAND=SELECTABLE -DSYNTHCAT_BUILD_TESTS=ON -DSYNTHCAT_BUILD_VST3=ON -DSYNTHCAT_BUILD_STANDALONE=OFF -DSYNTHCAT_JUCE_DIR=/path/to/JUCE-8.0.8 -DCMAKE_BUILD_TYPE=Release`.

```
cmake --build build --target SynthCatTests SynthCatMasteringToolkit_VST3
SYNTHCAT_EBU_TEST_DIR=/path/to/ebu-wavs xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --benchmark-phase-audit
xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --benchmark-phase-audit-reverse
```
Standalone sanitizer sources in tools/reference of overlay; compile from full source root using `g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I . tools/reference/ThreeBandDualPhaseStandalone.cpp -o dual-san`; run with ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 and UBSAN_OPTIONS=halt_on_error=1. For history use `-fsanitize=thread -pthread` in place of ASan/UBSan on ThreeBandHistoryIncrementalStandalone.cpp. Logs include baseline timeout and both benchmarks. No official WAVs or binaries redistributed.
