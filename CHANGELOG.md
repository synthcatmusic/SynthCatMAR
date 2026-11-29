# Changelog

Phase 5.7 (unreleased): initialize restored Auto Gain at prepare/reset; add startup and tail regressions; record paired benchmark.

Phase 5.7 (unreleased): optimize halfband FIR history layout without changing coefficients, latency or phase; legacy-stream regression and repeat benchmark pending.

Phase 5.7 (unreleased): reproducible standalone DSP performance benchmark and Windows/Linux CI artifacts; no audio-path changes.

Phase 5.7 (unreleased): optional reference Auto Gain with immutable covariance lookup, persisted parameter, UI and regression tests; CI pending.

Phase 5.7 (unreleased): live oversampling selection with bounded aligned-dry transition; clarified theoretical preview; CI pending.

Phase 5.7 (unreleased): 75% overlap for large FFT windows, actual-hop smoothing and cadence tests; no audio-path latency change.

Phase 5.7 (unreleased): improve saturation preview responsiveness with dedicated 60 Hz GUI timer, cached DFT basis and transfer points; no audio processing change.

Phase 5.7 audit increment (unreleased): active/requested oversampling status, graph scales, extreme finite composite output guard, expanded regression matrix; CI pending.

Phase 5.6 (unreleased candidate): saturation view with APVTS-bound controls and static transfer/harmonic preview; CI pending.

Phase 5.5b (unreleased candidate): register saturation in the processor, add stable host parameters and latency-aware regression tests; CI pending.

Phase 5.5a (unreleased): composite saturation engine with fixed dry/wet alignment and smooth model/enable transitions; host registration pending.

Phase 5.4 (unreleased): standalone 2 Hz DC blocker, optional bounded reference compensation with 50 ms ramp, tests and documentation; no active plugin or version change.

Phase 5.3 (unreleased): standalone five-control saturation layer, 20 ms smoothing, reference and tests; no active plugin or version change.

Phase 5.2 (unreleased): standalone fixed x2/x4/x8 FIR saturation oversampling, numerical reference and regression tests; no active plugin or version change.

All notable changes to SynthCat Mastering Toolkit. Versions follow `MAJOR.MINOR.PATCH`;
a MINOR bump = one completed development phase of the specification.

## Unreleased — Phase 5 development

- Phase 5.1: standalone fixed Tube, Tape, Transformer and Clean mathematical transfer curves, in-place block kernel, NumPy harmonic reference and golden fixtures, C++ precision/stability and allocation-tracking tests. No active saturation in the plugin, no version bump. Local standalone and ASan/UBSan checks passed; Windows CI pending. See [SATURATION.md](docs/SATURATION.md).

## [0.4.0] - Phase 4: spectrum and stereo analysis

### Added
- Calibrated one-sided FFT with six sizes and four windows (Hann, Hamming, Blackman-Harris, rectangular), independent PRE/POST stereo and BOTH overlay.
- Bounded paired SPSC capture, overlapping frame assembly, independent worker, coherent snapshots, gap/drop handling, bin-spacing and NO BIN display.
- Temporal power averaging, 1/12, 1/6 and 1/3 octave display smoothing; raw peak hold.
- Stereo correlation, side-energy width and R−L balance, vectorscope with x1–x16 display zoom, automatic zoom and fading trails.
- Temporary Mid/Side audition with 20 ms transitions, pre-audition measurement taps and host-declared offline guard.
- State v3 saves analysis preferences and active view, with defaults for v1/v2 and invalid fields. No new automatable parameter IDs; audition and measurements are excluded.
- Build provenance in editor header; independent DFT and snapshot stress probes and new regressions.

### Fixed and optimized
- Reject invalid module registrations and capacity overflow in Release as well as Debug.
- Copy only active FFT bins and scope points; report live capture drops; size-aware stale timeout; guard optional worker startup against allocation/thread-start failure.

### Validation and limitations
Build #24 ([run 46289622611](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46289622611), commit `62f4b71e2d35a6790aab36e0d83b8d99ce4c4a07`, 2026-11-29) passed Windows x64 Release (104 tests, 4081 checks, 0 failures, 1 allowed external EBU omission) and Debug CRT (104 tests, 4082 checks, 0 failures, 1 allowed external EBU omission). Release allocation tracking is partial (operator new only); Debug uses the CRT allocation hook. The Python archive preparer passed six tests. The official-file Windows job was skipped by design. The owner reported successful FL Studio operation and supplied a screenshot bearing the audited build revision, with live spectrum and zero reported drops. The earlier audition and preference checks were owner-reported on Builds #22 and #23 respectively. This is baseline evidence, not execution of the new version-bump commit.

Independent EBU and DFT results and isolated sanitizer coverage are described in [PHASE_4_AUDIT.md](docs/PHASE_4_AUDIT.md). True-peak edge error, finite gating storage, full-plugin profiling, cross-host testing and dependency review remain open. Version bump CI and owner merge approval are pending. No saturation or limiter introduced.

## [0.3.0] - Phase 3: loudness, peak and clipping measurement

### Added
- **Loudness meter** (`Source/DSP/LoudnessMeter`): ITU-R BS.1770 K-weighting (any sample rate), Momentary (400 ms), Short-term (3 s) and Integrated loudness with absolute (-70 LUFS) and relative (-10 LU) gating, Loudness Range per EBU Tech 3342, maxima since reset. Never derived from RMS.
- **True-peak meter** (`Source/DSP/TruePeakMeter`): polyphase oversampling (x4 / x2 / none by sample rate) with an exact phase-0 reproduction of the input, so true peak never reads below sample peak.
- **Clipping detector** (`Source/DSP/ClippingDetector`): per-channel clipped samples, clip events and inter-sample (ISP) over events against an adjustable threshold.
- **Metering engine** (`Source/DSP/Metering`): sample peak and true peak with hold, RMS (400 ms / 3 s / since reset), crest factor, a 10-minute loudness history (10 Hz) and a wait-free snapshot hand-over to the GUI. Read-only: it can never modify audio. Fixed memory, no allocation in the audio thread, bit-identical for any host block size, robust to NaN/Inf.
- **GUI**: loudness panel with I / S / M / LRA read-outs, history graph, true peak, sample peak, RMS, crest factor, clip and ISP counters, plus working controls: RESET, AUTO-RESET ON PLAY and OVER THRESHOLD. Existing visual identity kept; layout reorganised into a left (gain and level) and right (loudness) panel; minimum editor size is now 880 x 560.
- Parameters `meter_over_threshold` (-6 ... 0 dB, default 0) and `meter_auto_reset` (default off); both introduced with parameter version hint 2.
- **Validation**: 42 new tests, among them the EBU Tech 3341 / 3342 requirements regenerated from the specification (cases 1-5, 9-19, 20-23 regenerated, 3342 cases 1-4), comparison with an independent NumPy implementation (`tools/reference/make_golden.py`), K-weighting vs the BS.1770 table, sample-rate sweep 44.1-192 kHz, one-hour session, history wrap-around, lock-free mailbox stress test, CPU cost, allocation tracking, off-screen rendering of the editor, and a harness for the **official** EBU files (`SYNTHCAT_EBU_TEST_DIR`).
- `docs/MEASUREMENT.md` (definitions, accuracy, validation results, limitations); `tools/reference/`.
- CI: experimental job `windows-ebu-official-files` (downloads the EBU set, runs the tests with it, uploads editor screenshots). The two existing jobs are unchanged.

### Changed
- Version 0.3.0. State format version stays 2 (no structural change); parameters missing from a loaded state (written by 0.1.0 / 0.2.0) now return to their defaults instead of keeping the live value.
- `AllocationTracker.cpp`: the MSVC Debug-CRT hook returns `1` instead of `TRUE` (fix made by the project owner, commit fa29140, now part of the sources).
- Existing tests updated only where the parameter set grew (5 parameters instead of 3, frozen-ID table extended).

### Known limitations
At initial implementation: official EBU and Windows verification were pending. Subsequent hardening and validation are recorded in [Phase 3 follow-up](docs/PHASE_3_EBU_FOLLOWUP.md) and [Phase 4 audit](docs/PHASE_4_AUDIT.md). Mono/stereo only; estimated true peak; no formal BS.1770-5 certification.

## [0.2.0] - Phase 2: audio routing and parameter architecture

**Validated on Windows x64**: GitHub Actions jobs `windows-vst3` and `windows-tests-debug-crt` pass (commit fa29140; 40 tests, 888 checks, allocation tracking FULL on the MSVC Debug CRT), installed and tested in FL Studio. This is the baseline for 0.3.0.
Fixed during validation: `return TRUE;` did not compile in the MSVC Debug-CRT allocation hook (`TRUE` needs `<windows.h>`); replaced by `return 1;`.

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
- (resolved) Windows/MSVC build and FL Studio loading of 0.2.0 were validated by the project owner.

## [0.1.0] - Phase 1: project skeleton
- JUCE 8 / CMake VST3 skeleton, parameter architecture (`global_bypass`, `input_gain`, `output_gain`), click-free bypass and gain smoothing, sample-peak meters, resizable editor, test harness. Validated on Windows x64 (GitHub Actions) and in FL Studio.

Phase 4 consolidation follow-up: Builds #25 and #26 passed; owner demonstrated v0.4.0 in FL Studio and approved PR #2, merged at 40af0fe. No public release or tag created.
