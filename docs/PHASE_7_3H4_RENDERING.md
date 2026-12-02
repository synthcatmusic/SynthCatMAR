# Phase 7.3h4 — Lazy / clip-aware panel rendering

Local experimental candidate. No remote writes or GitHub Actions. Changes relative to 7.3h3 are confined to the two ThreeBandPanel files and three test/benchmark source files. No audio DSP, parameter schema, latency, state serialization or host mode policy changes. Apply exactly one patch, incremental on 7.3h3 or cumulative on f9d94470ef1054eaa691859b58d8b327da8c0dd0. Both patches checked and applied to corresponding local baseline files; resulting changed files compared byte-for-byte to the candidate.

## Implementation

- History data/dB cache updated during refresh; geometry marked dirty. Paths built only if live, the plot intersects the current graphics clip, and cached geometry is dirty. Resizing invalidates geometry. Hidden, released and reset history invalidates cached data; selecting a band changes stroke style without geometry rebuild.
- Clip checks for title, status, crossover, meters, graph and graph plot. Rounded background remains drawn through the current clip. Meter amplitude-to-dB conversion reused within each meter.
- UI snapshots of bypass, audition and crossover targets sampled during visible panel refresh. These are control targets, not DSP applied state. Status/crossover repaints requested only when their sampled state changes. Band selection requests a repaint of crossover and history. GUI thread only, no new DSP synchronization.
- Nominal timer 30 Hz, ring 512 bins/5.12s unchanged. No promise of immediate label refresh between timer ticks.

## Benchmarks

Same benchmark runner and flags compiled with h3 and h4 panel code. Linux Release, GCC, JUCE 8.0.8, Xvfb. A/B/B/A order (forward/reverse/forward/reverse); no compilation during timed runs. Test-only diagnostic adjustment after benchmarks does not affect the panel code or benchmark implementation. All eight benchmark runs exited 0.

Isolated benchmark: process three 480-sample stereo blocks of a deterministic three-tone signal at 48 kHz before each refresh, then draw the panel directly into a software image with a specified rectangular clip (title, status, graph or entire panel). The feed is outside the measurement. History prefilled, 20 warm-up and 200 measured iterations per clip, two modes and two editor sizes. 6400 measured operations per version. Not a real native window/compositor. Frame time includes refresh plus paint. Case metrics averaged across the two runs of a version; median percentage reduction across four mode/size cases.

| Clip | Frame p50 reduction | Cases improved | Frame p95 reduction |
|---|---:|---:|---:|
| Title | 28.37% | 4/4 | 35.08% |
| Status | 29.90% | 4/4 | 21.25% |
| Graph | 4.36% | 4/4 | -5.37% |
| Full | 1.24% | 3/4 | 3.11% |

Full processor/editor benchmark: ten cases (IIR/FIR, 48/96 kHz, buffers 32/64, up to three instances, closed/visible, bypassed/active); existing saturation/compressor/limiter active, fixed parameters and stereo tone, full history, 0.5s warmup and 1s paced measurement per case. Whole editor software snapshots at 30Hz, not partial paints. Processors serial on one audio thread. 27000 callbacks and 480 frames per version. All finite, live history and image checks passed. Median changes (positive is worse): audio service mean +3.65%, p95 +5.41%, refresh mean +50.24%, frame mean +5.79%, frame p95 +14.47%. Audio service over budget 78 -> 114, completion including wake-up delay over budget 336 -> 389, frame over budget 0 -> 0. Timing sensitive to host scheduling and CPU contention. No claim that GUI changes caused all audio differences; no DSP source changed. These results do not establish end-to-end improvement. Retain h3 as baseline and h4 as experimental alternative. Avoid another GUI optimization cycle before phase-mode and host validation unless profiling identifies a reproducible bottleneck.

## Reproduction

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSYNTHCAT_JUCE_DIR=/path/to/JUCE -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=OFF
cmake --build build --target SynthCatTests SynthCatMasteringToolkit_VST3 --parallel 3
SYNTHCAT_EBU_TEST_DIR=/path/to/ebu-wavs xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --benchmark-multiband-render
xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --benchmark-multiband-render-reverse
xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --benchmark-multiband
xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --benchmark-multiband-reverse
python3 compare_benchmarks.py logs-h4
```

For A/B reproduction, copy only Main.cpp and PluginBenchmark.cpp from this candidate to h3, build and preserve that binary before applying the panel changes. No Windows, actual host, listening, sanitizer, 192kHz performance or production mode switching validation in this increment. Existing compiler warnings remain. Linux conventional OFF VST3 linked; experimental processors exercised by explicit mode constructors, not newly linked IIR/FIR VST3 wrappers.

## Regression and rendering comparison

Final full runner: 157 subtests, 26983 checks passed, 0 failures, 0 skips. Official EBU: 64/64 WAVs, 118 comparisons, 0 numerical failures, 0 missing and 0 invalid. The first run failed four strict title clipping pixel equality checks (tests-first.log/exit preserved); status and history clips were identical. The adjusted assertion measures mismatch count and maximum per-channel 8-bit difference: at most one pixel and one channel level per title region. Final diagnostic shows one pixel at (12,17) with maximum channel delta 1 in each of four mode/size cases, at the clip boundary; no visual evidence of larger regression. This is a bounded rasterizer tolerance, not proof of bit-exact visual output; no GUI implementation change between the two runs. Other region comparisons remain exact. Tests also check deferred construction, reuse without new data, selection without geometry rebuild and bypass state updates without new audio. Final logs include the failed original strict run and the passing revised run. Tests are executed with explicit IIR/FIR processor modes and software rendering, not real DAWs.
