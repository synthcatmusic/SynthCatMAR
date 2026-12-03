# EQ preview — pre-build audit A (not a release)

Base: exact local `SMT_EQ_Preview_Source.zip` (519 entries). Focused review of the integrated EQ capture, display lifecycle, graph invalidation, parameter mapping, preset restore and chain latency; representative DSP regressions across Phases 8.1–8.10d. Not an exhaustive source audit or full plugin validation. No remote writes or Actions. No changes to DSP kernels, parameter IDs/defaults/ranges, plugin IDs, or project version.

## Findings and changes

1. **Unneeded programme capture** (performance). `EQHostModule` previously called `EQProgrammeCapture::before/after` even with the analyzer off or editor hidden. New request token is atomic; only audio owner resets history and adopts requests at a block boundary. Capture starts disabled in the host, follows EQ panel visibility and analyzer view, and is disabled on editor destruction. Standalone capture defaults remain enabled for existing tests. The request token is stamped into each frame and FFT result; results from a prior enable cycle are discarded even if toggled off/on between callbacks. Restart waits for the full latency alignment and one complete 4096-sample window, smoothing starts fresh. This does not disable EQ DSP, general SMT analysis or separate EQ display telemetry. Visibility and actual host lifecycle still need runtime checks. One editor/one UI reader contract remains.
2. **Stale active bank UI after failed preparation** (correctness). Processor stream may be active even when EQ preparation has failed. Previously the panel kept its last live snapshot when reads failed while stream was active. `displayAvailable` now gates display reads and accepted revision, reset before stop/prepare, published after successful automatic controller prepare. Panel clears live status if stream is inactive or accepted revision is zero. Added native prepare/reject/recover regression. Full APVTS/runtime test is not executed. Invalid prepare still passes dry with no EQ latency; this behavior needs explicit UX/host acceptance, especially when restoring a latency-incompatible preset.
3. **Redundant stationary response calculations** (performance). Previous UI used all 824 controls for invalidation, potentially rebuilding a costly FIR graph for threshold, ratio, release, spectrum parameters or reserved latency changes. `sameStationaryGraph` classifies phase, relevant FIR resolution, filter geometry/enable and dynamic enable as graph dependencies. Decode/validation still runs on any changed configuration; invalid edits hide the curve and a return to validity requests it again. The stationary curve excludes time-varying attenuation; live telemetry is unaffected. No GUI FPS or CPU improvement quantified.

## Executed tests (GCC 14.2, C++17)

| Test | Result |
|---|---:|
| New capture lifecycle optimized | 30,368,294 checks |
| New capture lifecycle ASan+UBSan | 30,065,153 checks |
| New capture lifecycle TSan concurrent-only | 30,405,226 checks |
| New graph invalidation optimized | 2,496 checks |
| New graph invalidation ASan+UBSan | 2,496 checks |
| Programme analyzer regression | 7,122,971 checks |
| Static biquad | 3,873,604 checks |
| Fractional cut | 5,732,134 checks |
| Phase hybrid | 1,191,333 checks |
| Linear matrix | 662,724 checks |
| Staged spectral | 22,066,812 checks |
| Automatic host controller | 7,444 checks (1,000 publications; 13 audio callbacks in this run) |
| Graph worker | 151,694 checks |
| Inspector | 261,709 checks |
| Programme allocation | 0 ordinary new/new[] and delete/delete[] in 204,800 stereo frames |

All listed runs passed with no reported failures. Counts depend on scheduling, sample-by-sample assertions, and test scope; they are not independent test-case counts. New optimized suites and representative optimized regressions total 71,441,215 checks. Full sanitizer coverage of all historical DSP was not rerun. Fractional cutoff error 6.35684e-08 dB; max response deviation 0.0377721 dB in that suite. Linear matrix normalized error 6.16785922779e-16; phase hybrid normalized comparison error 0. Staged spectral exact regression. Syntax-only JUCE 8.0.8 validation succeeded for PluginProcessor.cpp, PluginEditor.cpp, EQPanelRenderTests.cpp and EQAutomaticHostIntegrationTests.cpp; test assertions with unsigned int adjusted to bool to avoid JUCE String stream ambiguity. Tests are not linked or run against full JUCE GUI/APVTS. No new combined benchmark.

From integrated source, build standalone tests:
```
g++ -std=c++17 -O3 -ffp-contract=off -pthread -I. -ISource tools/reference/eq/eq_capture_lifecycle_test.cpp -o capture_test && ./capture_test
g++ -std=c++17 -O3 -ffp-contract=off -pthread -I. -ISource tools/reference/eq/eq_graph_invalidation_test.cpp -o graph_invalidation_test && ./graph_invalidation_test
```
Historical regression sources not copied into original full preview snapshot are in the Phase 8.10d cumulative ZIP (`tools/reference/eq/`); compile against this audited source tree via `-I. -ISource`. For ASan/UBSan use `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`; for TSan `-O1 -g -fsanitize=thread -fno-pie -no-pie`, run lifecycle test with `--concurrent`.

## Remaining gates

- Linux development headers still missing (see Phase 8.10d report); no new full CMake attempt or VST3 binary. Full build/test runner on Linux/Windows, real state persistence, GUI screenshots/gestures, editor lifetime, PDC and FL Studio/REAPER acceptance. Validate multiple editor lifecycle if a host permits it; SPSC assumes one UI reader. No sample-accurate EQ automation; controls intentionally non-automatable except bypass. Host restore gate only suppresses snapshots crossing a bulk restore, not already queued requests. Invalid configuration on stopped prepare currently leaves EQ dry and reports status; decide fallback/reservation policy after real host test. Check latency changes on restored presets and prevent unexpected silence/delay. Measure CPU, callback deadlines, capture OFF/ON and GUI responsiveness in full chain. Review all historical DSP/concurrency and sanitizer suites independently; no exhaustive correctness or real-time guarantee.
- Host acceptance: backup approved VST3 (same plugin ID), enable experimental EQ; neutral/bypass null and PDC test; 44.1/48/96/192 kHz and 64/256/1024/irregular blocks; minimum/analog/linear with compatible budgets; drag Bell/Shelf, dynamic sidechain isolation, spectral regions; compare latency through local/global bypass and chain reorder; hide/reopen analyzer and editor; save/reopen older and preview presets; incompatible budget and valid reprepare; verify ratio text; measure CPU and GUI; record results separately. Never merge main or publish without owner approval.
- This snapshot supersedes the old *integrated source* for local validation. The historical cumulative installer is unchanged; to use it instead, apply the separate audit patch to its exact 8.10d integrated output. No automatic release, no version bump.
