# Phase 8.11d-perf1 — shared spectral detector goals

Base 1706d6a. Optimize only the parametric spectral detector's redundant computation: precompute groups at prepare time using identical bin domain, key source, prominence, ratio, cap, gate, stereo link, radius, guard and smoothing. The first non-alias member computes the original smoothed/clamped detector goal; later members reuse it before applying their own mask and independent attack/release state, peak and max-combination. Exact duplicate trajectories keep their existing alias optimization. Legacy hard regions never participate in these new groups; the reference implementation remains the oracle. No parameter IDs, state, presets, latency, scheduler job count, bank topology or transition policy changed. No approximation or bin truncation; cache allocation happens at prepare, never at process/reset. Requires documented ascending processBand order, as used by both process() and staged scheduler. Benefits depend on detector equivalence; different source/ratio/cap/detector settings do not share.

## Local validation
Exact previous engine header hash 56f3e0c6355d7a544c4eaf08d6135ab7ece0fc33; changed header and new test verified by Git blob hash. GCC C++17 -O2 strict warnings: 3,341,110 envelope regression checks PASS; new multiframe reference/optimized comparison -ffp-contract=off: 33,210,912 exact equality checks PASS (six rates, FFT 1024/8192, overlaps 2/8, mono/stereo, eight frames, reset, changing sidechain availability, partial/full stereo link, different detector groups, full aliases and legacy/disabled/neutral bands). New comparison independently passed ASan/UBSan with leak detection. Legacy staged fingerprint remains 545053d7d03d43fa. Rebuilt expanded CTest suite Release: 24/24 passed, 0 failed. Both versions of stress probe passed 36 scenarios, 6,135,624 finite output channel-sample values, fixed reserve and active bank transition assertions, zero intercepted ordinary new/new[] and delete/delete[] in process/reset.

## Paired performance measurement
Same virtualized local host, same test source, both compiled GCC -O3 -DNDEBUG -ffp-contract=off -pthread; sequential old/new runs, not a statistically controlled benchmark. Isolated controller wall-clock callback duration / available block duration, not entire plugin CPU. 257-sample blocks, 24 distinct masks/timings with shared detector settings:
| Configuration | Old steady mean | New steady mean | Old transition mean | New transition mean |
|---|---:|---:|---:|---:|
| 48 kHz, FFT 2048, overlap 4 | 5.29971% | 3.03107% | 10.2103% | 6.39039% |
| 192 kHz, FFT 8192, overlap 8 | 46.2504% | 24.9382% | 103.736% | 48.8038% |

At 192 kHz/8192/8/24, transition p99 220.069% -> 90.7901%, maximum 715.096% -> 91.911% in this paired run. Another optimized run had occasional >100% peaks, so no general deadline guarantee. Benchmark covers common detector groups, not worst-case all-distinct detectors. Structural Q/range edits still create dual banks; next incremental work should target safe same-topology publication, preserving detector histories, and profile mixed detector groups/auxiliary inputs. Do not mark realtime gate closed.

Reproduce CTest using docs/PHASE_8_11_CONSOLIDATED_LOCAL_AUDIT.md. For standalone exact comparison:
```
g++ -std=c++17 -O2 -ffp-contract=off -Wall -Wextra -Wpedantic -Werror -I. tools/reference/eq/fineq_shared_detector_test.cpp -o fineq_shared_detector_test
./fineq_shared_detector_test
```
Native JUCE build, loaded VST3 and actual DAW validation remain pending. No new Actions requested, no main merge, no release.
