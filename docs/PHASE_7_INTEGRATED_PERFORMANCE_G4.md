# Phase 7.1g4 — offline integrated validation and paired performance

Reference A: 62a21486ca2aa19fb571dc0ed77b542511ef3162. Optimized B: ee4426cce91ed4c5bb523c9d7a2cd0d3a7c31c37 (g1–g3b including lookahead). Recovered original 0b1f221 ZIP with GitHub compare patches. Verified the five A and 14 B changed compilation-input blobs individually against GitHub and matched sorted Source/ plus root CMakeLists.txt path/Git-SHA-1 manifests (FNV-1a 64 fingerprints: A 156 files eb9e531a353825e1; B 157 files d6aa3d10b48ef684). Docs, workflows and reference tools outside Source/ were not reconstructed; this is a build-input overlay, not a complete checkout. JUCE 8.0.8 from owner ZIP; 18 Debian 13.3 packages installed offline; GCC 14.2, CMake 3.31.6, Ninja Release -O2 -DNDEBUG, 2 jobs. Both complete Linux VST3 and SynthCatTests builds exit 0. B incrementally built in same absolute source/build path (24 tasks), retaining the A test executable before switching. Both binaries have unknown embedded revision because no Git metadata; manifest and SHA-256 evidence identify the builds. A test binary d42e3d60627d0d59af090260cf5aeaaf5bda6edbf44228c6e92b47f16d964cd0, B df199e94a910cbe05401580a0bad4cb68f3301696e8d6534767195122713c252. B strict suite under Xvfb --fail-on-skip with official EBU v5 ZIP (pinned hash, 70 staged WAVs): 139 registered, 24487 passed checks, 0 failures, 0 skipped, exit 0. Official harness 64/64 WAVs selected, 118 comparisons, 0 numerical failures/missing/invalid. Offscreen editor captures generated. A was compiled but its prior strict result was not rerun here. Existing compiler warnings remain. No host or certification claim.

## Paired performance

Identical PluginBenchmark.cpp blob 49121e2ad58bf4621fa051ea944cdae8c9a706ac in both. New Python orchestration tool tools/benchmark/paired_plugin_benchmark.py runs sequential ABBA, records binary hashes and environment, checks exit, valid output and comparable case/sample budgets, writes raw CSV and paired summary. Python self-comparison and six negative controls (missing/duplicate case, nonfinite timing, impossible count, functional failure, unequal sample counts) passed. Local tool blob db7d3b027862788f75eb10352844067360996d9c. No compile during measurements. Shared Linux, CPU affinity 0–4, quota four cores, RAM 4 GiB; Xvfb software snapshots. One ABBA round (two pairs), 11 scenarios per run, 2630 audio blocks and 240 GUI batches per run. All four executions exit 0; finite output, valid images, live spectrum, 0 analysis dropped samples.

| Metric | A | B |
|---|---:|---:|
| Audio blocks | 5260 | 5260 |
| GUI batches | 480 | 480 |
| Audio service overruns | 40 | 23 |
| Scheduled completion overruns | 141 | 70 |
| Frame budget overruns | 7 | 2 |
| Analysis drops | 0 | 0 |

Completion includes service overruns; not additive. Median across scenarios of per-case median paired B/A ratios: audio mean .86850, audio p95 .86847 (7/11 faster), completion p95 .66749, frame mean .83406 (8/8 faster), frame p95 .80293 (7/8 faster). Three active compressor editors: completion overrun 65 -> 8; p95 audio median per run 5.535 -> 3.343 ms, frame p95 31.829 -> 24.380 ms. Other cases regressed, including closed/default and three closed instances audio p95; 96k/128 spectrum completion 26 -> 30 and frame p95 ratio 1.097. Individual runs A service 34/6, B 13/10; completion A 105/36, B 50/20; frame overruns A 7/0, B 0/2. Significant shared-environment noise; per-run p95 medians are not pooled percentiles. These short runs (about 1 measured second per scenario) do not cover a full long-history ring, native compositor, input interaction, memory growth, real host audio, or hard realtime. Cannot isolate each optimization or accept/reject FFT individually from whole-plugin results. Encouraging aggregate evidence, not proof deadline issues solved. Keep Windows, FL Studio/REAPER/Ableton and longer controlled runs outstanding.

Reproduce with locally built trusted same-configuration binaries:
```sh
python3 tools/benchmark/paired_plugin_benchmark.py --baseline /path/to/SynthCatTests-A --candidate /path/to/SynthCatTests-B --rounds 1 --output paired-results
```

## Offline recovery

Saved private local build-input snapshot (not complete repo) and gzip build cache 46,722,571 bytes. Actual restore at identical absolute workspace recovered VST3 and SynthCatTests byte-identical; Ninja revalidation scheduled 46 tasks and was interrupted by the tool time limit after 11 completed. Original complete build restored to active path. Cache recovery succeeds for binaries, but cannot promise zero recompilation or persistence across sessions. No source/audio/binaries/cache committed or publicly published. No production code, parameter/state/version or workflow changes in this increment. Single [skip ci] commit on feature/phase-7, no main merge, PR, release or workflow dispatch. Follow up on timing tails and native Windows/host validation; keep FFT provisional until targeted profiling, before release.
