# Phase 8.11 consolidated local audit — c2 through d2b2

Audited head f5885ff (six commits / 43 changed or added files after Windows Build #79 at 602164c). Build #79 is historical evidence for b2/c1 only, not for this candidate. Linux x86_64 virtualized AMD EPYC 9V74, GCC 14.2.0, C++17. Reconstructed local source from earlier snapshot and staged patches. Verified the changed standalone DSP/editor model headers and eight new test blobs, factory catalogue, source ID-audit inputs, and headless CMake file against remote Git blob hashes. This is not a full clean checkout/build of all JUCE files.

## Executed locally
- Original headless CTest: 13/13 PASS. Expanded headless CTest Release: 23/23 PASS, zero test failures.
- Eight newer model/DSP test executables rebuilt with strict GCC warnings and optimized settings: 5,118,598 checks total, all passed. Independently rebuilt all eight with ASan/UBSan and leak detection enabled: same 5,118,598 checks, all passed. No sanitizer findings reported in these runs.
- Counts: band model 2109; graph interaction 15912; group drag 71448; viewport 111106; spectral envelope 3341110; spectral node mapping 100766; automatic unified controller 1439364; spectral editing 36783.
- Exact current factory catalogue and smoke test: 204 unique presets, 1149 valid rate/layout configurations (44.1/48/96 kHz mono/stereo), 75 expected mono-only rejections of stereo-specific recipes, 22,493,952 finite sample values checked, peak 0.244546 for test stimuli, zero failures.
- Legacy staged spectral probe: prior compiled baseline and newly compiled candidate both emit FNV fingerprint 545053d7d03d43fa. Limited to the probe's stimuli, rates, FFTs and layouts; not universal equivalence.
- Source ID audit: 926 unique IDs in largest layout, 78 legacy + 848 EQ; no full 32-bit or masked 31-bit collisions or reserved IDs; plugin identity constants retained. Not a loaded VST3 manifest audit.
- Added spectral stress/allocation probe: 36 stereo scenarios, 1/8/24 distinct spectral nodes, 48/96/192 kHz, FFT 2048/8192, overlap 4/8, block size 257, 12000-sample reserve, steady processing and structural transition after a Q edit. 6,135,624 finite output channel-sample values, all transitions reached requested bank, fixed PDC retained, zero intercepted ordinary C++ new/new[] and delete/delete[] calls in process/reset. No claim about every allocator, lock or OS path.

## Performance gate remains open
Measured wall-clock callback duration divided by block duration, not total plugin CPU. Two direct runs and CTest run; virtualized host scheduling affects tails. Representative isolated optimized run mean percentages for 48 kHz/FFT 2048/overlap 4: 1 node 1.75 steady / 3.62 transition; 8 nodes 4.54 / 6.86; 24 nodes 7.70 / 14.08. At 192 kHz/FFT 8192/overlap 8/24 nodes: 63.18 steady / 131.90 transition, p99 160.39 / 259.54. At 192 kHz/FFT 2048/overlap 8/24 nodes: 62.01 / 118.54. CTest run also showed deadline overruns, including some lower-rate tail spikes. The test passes finite-output, bank, latency and allocation assertions only; timing is diagnostic, not a passed realtime threshold. Do not equate correctness PASS with production realtime acceptance. Full-bin detector work and dual-bank warm/crossfade are suspected contributors from the code. Profile them separately; optimize incremental same-topology spectral edits and bounded envelope work without changing numerical behavior, or explicitly constrain unsupported configurations. Retest on target hardware. Preserve legacy output and constant PDC. No DSP changes or weakened tests in this audit commit.

## Reproduce
```
cmake -S tools/reference/eq/headless -B build-fineq-headless -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-fineq-headless --parallel 3
ctest --test-dir build-fineq-headless -j 1 --output-on-failure
ctest --test-dir build-fineq-headless -R fineq_spectral_rt_test -V
python tools/reference/eq/audit_d_identity.py
```
For each of the eight fineq model/DSP tests, compile independently with GCC C++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread -I. -ISource -ISource/GUI/Modules; run with ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1. Allocation override probe is deliberately a separate ordinary optimized executable.

## Blocking items
Owner's prior Linux dependency archive recovered; JUCE 8.0.8 source not present in it or current local filesystem; codeload.github.com DNS resolution failed in this environment. Full native JUCE build, APVTS migration tests, actual VST3 manifest, offscreen rendering and mouse dispatch, full chain allocation/performance, official EBU and FL Studio/REAPER/Ableton checks remain pending. No new VST3 binary generated. No Actions requested, no main merge, no release. Recommend addressing spectral performance before density/adaptive threshold and completing native validation before calling this a usable new preview.
