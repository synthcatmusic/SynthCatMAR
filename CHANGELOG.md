# Changelog

All notable changes to SynthCat Mastering Toolkit. Versions follow `MAJOR.MINOR.PATCH`;
a MINOR bump = one completed development phase of the specification.

## [0.2.0] - Phase 2: audio routing and parameter architecture

### Added
- **Module chain engine** (`Source/DSP/Chain`): ordered chain of `ProcessingModule`s with
  - anchored (first/last) and freely reorderable modules,
  - independent, automatable-ready per-module bypass (20 ms crossfade, "warm" bypass keeps module state),
  - **latency compensation**: a bypassed module outputs its input delayed by its own latency; total chain latency is the sum of module latencies and never changes with bypass state or order,
  - **click-free, dropout-free reordering**: crossfade (15 ms) to the latency-aligned original signal, swap while only that signal is audible, wait for module state to refill, crossfade back,
  - lock-free message-thread -> audio-thread control (single 64-bit order mailbox), preallocated buffers, sample-accurate and block-size-independent behaviour.
- Global bypass now uses the same latency-aligned dry path and reports/keeps total latency (`setLatencySamples` is set from the chain in `prepareToPlay`).
- Input/output gain are now real chain modules (`GainModule`, anchored first/last). Behaviour is unchanged from 0.1.0.
- **Versioned state** (`Source/State`): state version 2 stores the module order in a `CHAIN` node. States from 0.1.0 (version 1) load unchanged; states from newer versions load best-effort; corrupt or invalid orders are repaired deterministically.
- Documented parameter / module ID naming scheme and a frozen-ID regression test.
- **Test infrastructure**: tests now report explicit skips; the runner exits non-zero when no tests ran, when no assertion ran, or when a sub-test asserted nothing without being marked skipped; `--fail-on-skip` option; runner policy is itself unit tested.
- **Allocation tracking** investigation for Windows/MSVC (see `docs/ALLOCATION_TRACKING.md`): per-platform strategy with an explicit coverage level printed by the test runner.
- 29 new tests (chain, state, runner policy, processor latency) on top of the 11 regression tests from 0.1.0, including a 60 s randomized soak test.
- `docs/ARCHITECTURE.md`.

### Changed
- Version bumped to 0.2.0. State format version 1 -> 2.
- Peak meters are now measured once per host block instead of once per internal chunk (display only).
- CI: the existing `windows-vst3` job is unchanged. An experimental `windows-tests-debug-crt` job (allowed to fail) was added.

### Not changed / known limitations
- No user-visible modules yet: the plugin still offers input gain, output gain, global bypass and sample-peak meters. The reorder and per-module bypass engine is exercised by tests with probe modules and will surface in the UI as real modules arrive in Phases 5-8.
- A reorder briefly (~30 ms plus total latency) replaces the processed signal with the latency-aligned unprocessed signal. It never mutes or clicks, but the processed character is momentarily absent. Seamless reordering would require duplicating every module's state.
- Module latency is fixed per `prepareToPlay`; latency that depends on parameters will need a host-notified re-prepare (to be designed with the limiter in Phase 6).
- Allocation tracking on MSVC Release is partial (operator new only). Full coverage needs the Debug CRT job, which is unverified.
- Windows/MSVC build of 0.2.0 and loading in FL Studio are pending user validation.

## [0.1.0] - Phase 1: project skeleton
- JUCE 8 / CMake VST3 skeleton, parameter architecture (`global_bypass`, `input_gain`, `output_gain`), click-free bypass and gain smoothing, sample-peak meters, resizable editor, test harness. Validated on Windows x64 (GitHub Actions) and in FL Studio.
