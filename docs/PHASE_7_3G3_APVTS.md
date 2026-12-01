# Phase 7.3g3 — experimental multiband APVTS integration

Local candidate, not a release. Based on Phase 7.3g2 and remote development commit `f9d94470ef1054eaa691859b58d8b327da8c0dd0`. The original Parameters.h Git blob `e4408f8ac24b2912da32454915d7ffcc783d8978` was independently checked against GitHub. All four modified files are included; the cumulative overlay additionally contains the preceding g2 integration files.

## Implementation

- OFF (default factory configuration) retains its original 35 parameters. Experimental IIR has 72 total and FIR 70 total. New append-only parameter IDs use version hint 7; existing IDs and state schema v3 are unchanged. The experimental layouts are not interchangeable production releases; hosts may cache parameter layouts for a plugin identity. Phase mode remains fixed for the processor lifetime and is not a state parameter or a live host switch.
- Both experimental modes expose `multiband_bypass` (default true), `multiband_mix` (100%), and 11 controls per band under `multiband_low_`, `multiband_mid_`, `multiband_high_`: threshold (-80..0 dBFS, default -18), ratio (1..40, default 2), knee (0..24 dB, default 6), attack (.01..1000 ms, default 10), release (1..5000 ms, default 100), makeup (-24..24 dB, default 0), mix (0..100%, default 100), stereo_link (0..100%, default 100), detector (Peak/RMS, default Peak), solo and mute (default false).
- IIR additionally exposes low cutoff (150..800 Hz, default 180) and high cutoff (1500..8000 Hz, default 2500). Cutoff targets smooth in the IIR core. FIR retains fixed 180/2500 Hz and does not expose cutoff parameters until the non-audio producer has been integrated.
- The module caches APVTS atomic pointers at construction, reads finite values at prepare/reset and processing chunk boundaries, and hands the targets to the previously tested routing core (20 ms smoothing, no coefficient allocation in callback). ModuleChain owns raw warm bypass, driven by APVTS. Multiple simultaneous parameter writes need not form an atomic transaction; host sample-accurate event offsets are not implemented or claimed. Solo/mute are processing controls, saved in state and affecting rendered audio (not monitor-only). Global mix below 100% can include unprocessed bands; mute overrides solo on the wet path.
- Existing state migration fills missing APVTS parameter IDs from their defaults, including bypass. Phase mode is not selected by loading a state. No new state schema, GUI, factory presets, mode switch or FIR worker lifecycle. Legacy OFF projects preserve the ordinary layout; an experimental FIR instance necessarily adds its fixed FIR latency. The existing chain handles order repair and reports total latency on prepare. The raw IIR bypass transition can still cause phase interference. No live latency updates are attempted.

## Reproduction

Choose **one** patch: `phase-7.3g3-cumulative.patch` for a clean checkout of remote f9d9447 (includes 7.3g2); or `phase-7.3g3-incremental.patch` for the exact local 7.3g2 code. Run `git apply --check` first, then `git apply`. The overlay is for review and recovery, not for overwriting unrelated changes. Both patches were applied to temporary local baseline trees and all resulting files compared byte-for-byte to the compiled sources. The temporary git commits are not upstream commits.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSYNTHCAT_JUCE_DIR=/path/to/JUCE-8.0.8 -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=OFF
cmake --build build --target SynthCatTests SynthCatMasteringToolkit_VST3 --parallel 3
SYNTHCAT_EBU_TEST_DIR=/path/to/extracted/ebu xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
# Build experimental factory variants separately, not distributed here:
cmake -S . -B build -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=IIR
cmake --build build --target SynthCatMasteringToolkit_VST3 --parallel 2
cmake -S . -B build -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=FIR
cmake --build build --target SynthCatMasteringToolkit_VST3 --parallel 2
cmake -S . -B build -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=OFF
cmake --build build --target SynthCatMasteringToolkit_VST3 --parallel 2
```

## Observed results

- Initial full suite: 151 results, 25,272 checks, 0 failed, 0 skipped. After extending the automation test: 152 results, 25,428 checks, 0 failed, 0 skipped, exit 0. Final run used explicit IIR/FIR processor construction with the factory OFF.
- Official EBU metering harness: 64/64 WAVs, 118 comparisons, 0 numerical failures, 0 missing, 0 invalid. This validates existing metering behavior, not an EBU certification of the new dynamics module.
- Six multiband subtests: 675 checks (9 registration/order, 204 latency/bypass/reference, 294 persistence/defaults, 4 nondefault reference, 156 live automation/reset, 8 allocation/irregular chunks). The live automation test compares 72 changes in four mode/channel combinations against the same routing core, using block sizes 17/257/2048, mid-ramp retargeting and two resets. This verifies adapter wiring, not a new independent DSP oracle. 24 previous rate/channel/mode cases passed. No tracked allocations in the tested processing regions, using the existing Linux linker-wrapped malloc/calloc/realloc and operator-new instrumentation; not exhaustive platform-wide coverage.
- VST3 Linux Release compiled/linked successfully for IIR, FIR and OFF. Final build restored to OFF. Hashes of the binaries recorded; binaries not bundled. Compiler warnings remain. No new whole-plugin sanitizer run, integrated CPU benchmark, native Windows compilation, host automation, actual PDC measurement, listening test, or GUI for multiband.
- No GitHub writes, Actions dispatch or main merge. No version bump or public release.

## Next

7.3h: design an experimental multiband panel with actual APVTS attachments, per-band telemetry/GR, responsive layout and offline rendering tests. Keep unsupported cutoff/mode controls out of the UI; decide phase-mode identity/latency policy before public release. Explicitly label the solo/mute export behavior. Integrated CPU and DAW tests are still required.
