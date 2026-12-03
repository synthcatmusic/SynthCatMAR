# Phase 8.11d-perf2d — spectral performance and continuity audit

Audited base 3b3c81b. No production DSP changes in this audit. Registered a paired benchmark and continuity regression in the headless CTest suite. Core local files verified against the remote source hashes from perf2c; test and CMake blobs verified byte-for-byte before publication. Linux x86_64 virtualized AMD EPYC 9V74, GCC 14.2.0.

## Results
Standalone GCC C++17 -O3 -DNDEBUG -ffp-contract=off strict warning build: 2,766,765 checks passed. Independent ASan/UBSan build, leak detection enabled, halt-on-error: same 2,766,765 checks passed, no reported findings. Full local Release headless CTest 28/28 passed in 15.66 seconds. No native JUCE build or DAW claim. Prior allocation stress remains in the suite; the new test itself is not an allocation interception test.

### Same-edit paired route comparison
24 enabled distinct spectral nodes, minimum phase neutral static gain, stereo, 12000-sample reserve, 257-sample blocks. Identical programme/sidechain samples and one depth edit to -3 dB on slot 7, normal controller incremental path versus forcing the structural path through AutomaticEQBridge. Compare callback wall-clock duration divided by available audio time, excluding producer work and test-buffer generation. Both routes reach the requested configuration, keep reserve, and produce finite samples. For heterogeneous groups, distinct ratios, depths and internal/pre/external key sources with periodic loss of the external key; shared case uses common detector settings initially. Sequential runs on virtualized hardware, not a statistically controlled target-hardware benchmark; timing is diagnostic, not a hard correctness assertion. Second optimized direct run:

| Rate / FFT / overlap | Detectors | Incremental mean / p99 / max % | Structural mean / p99 / max % |
|---|---|---|---|
| 48k / 2048 / 4 | shared | 3.479 / 7.142 / 7.511 | 6.575 / 12.922 / 15.707 |
| 48k / 2048 / 4 | heterogeneous | 6.605 / 11.104 / 11.153 | 12.427 / 15.592 / 16.625 |
| 96k / 8192 / 8 | shared | 14.288 / 32.040 / 63.769 | 26.188 / 61.754 / 66.794 |
| 96k / 8192 / 8 | heterogeneous | 26.720 / 39.109 / 41.833 | 51.094 / 74.561 / 125.822 |
| 192k / 8192 / 8 | shared | 25.591 / 49.348 / 50.069 | 47.206 / 93.083 / 104.527 |
| 192k / 8192 / 8 | heterogeneous | 52.589 / 86.929 / 92.586 | 115.159 / 565.351 / 701.184 |

First exploratory optimized run before adding the independent settled-audio probe also showed 192k heterogeneous incremental mean 51.618%, structural mean 96.536%. Large timing tails vary with scheduling. Do not equate correctness PASS with a passed realtime deadline gate; structural overruns remain, and full SMT and different machines must be tested separately.

### Continuity and selectivity
32 rapid mixed neutral frequency/Q/depth/timing edits across eight spectral nodes at identical sample offsets, repeated with host partitions of 61 and 257 samples. Four rates (44.1/48/96/192 kHz), both layouts, intermittent external keys, fixed reservation. Eight scenarios, 705984 compared channel-sample values, exact equality, no bank rebuild, last incremental revision adopted in each case.
Independent settled-output probe: mono at 48k, FFT2048, Q2, depth18 dB, attack5ms, release40ms; move from 750 to 6000 Hz with simultaneous 0.15 and 0.12 amplitude tones. 750 Hz output amplitude 0.023900981 -> 0.150000035; 6000 Hz 0.120000045 -> 0.018994358. Last 8192 samples after 65536-sample settling agree within 1e-5 with independently prepared final bank (printed max error 0.000000000). Peak adjacent-sample difference 0.087249905, diagnostic only (includes normal signal energy). Neither partition invariance nor settled equality proves all transients are inaudible, or universal click-free operation. No musical listening test yet.

## Reproduce
```
g++ -std=c++17 -O3 -DNDEBUG -ffp-contract=off -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/eq/fineq_spectral_continuity_test.cpp -o fineq_spectral_continuity_test
./fineq_spectral_continuity_test
g++ -std=c++17 -O1 -g -ffp-contract=off -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread -I. tools/reference/eq/fineq_spectral_continuity_test.cpp -o fineq_spectral_continuity_san
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ./fineq_spectral_continuity_san
cmake -S tools/reference/eq/headless -B build-fineq-headless -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-fineq-headless --parallel 2
ctest --test-dir build-fineq-headless -j 1 --output-on-failure
```
## Decision
Audit regression coverage passed, realtime qualification remains open. Recommend native JUCE consolidation and host listening/interaction validation before expanding the spectral controls, and a separate bounded-cost structural transition/FFT scheduling optimization or explicit supported-config policy for worst-case loads. Do not silently drop DSP quality or disable bands. Prior native build blocker (JUCE 8.0.8 source absent) remains unresolved. No new Actions requested; no merge to main, release, or VST3 binary generated.
