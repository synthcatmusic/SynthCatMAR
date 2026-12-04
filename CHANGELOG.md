# Changelog

All notable changes to SynthCat Mastering Toolkit. Versions follow `MAJOR.MINOR.PATCH`; a MINOR bump marks one development phase. Candidate entries are not public releases.

## [Unreleased] — FineQ preview checkpoint — Build #86

- 24-slot static/dynamic/spectral EQ, original graph-first interface, 212 factory presets (eight hybrid additions), Match and measured Auto Gain, global parameter history and right-click host context menu.
- Retain last navigation and logical window dimensions per live instance, without changing project-state format. Smaller floating knobs and drag-over opacity.
- Windows Release at 32e771d: 264 sections, 494,122 checks passed, zero failed, one permitted missing EBU corpus skip. Owner reports smooth operation in FL Studio. No main merge, distribution version bump or release; full host and release gates remain open. See [baseline](docs/FINEQ_BUILD_86_BASELINE.md).

## [0.7.1] — Owner-approved navigation integration (2026-12-02)

- Replace the separately validated Signal Chain page with two footer modes and fixed analysis tabs or draggable processing tabs, matching the approved layout.
- Preserve state v3, parameter IDs, DSP, latency, anchors and default order. Commit routing on drop only; cancel stale drags after host restore. Locked limiter, keyboard reordering and reset.
- Added GUI regression tests for disabled/selectable multiband, anchors, live mailbox, transition completion, latency, recall, reset and layouts. Build #68 passed: 170 tests, 30,136 Release / 30,122 Debug CRT checks, no failures, one expected external EBU omission per suite. Owner reported all DAW checks passed and explicitly approved integration. Final suffix-only change not separately tested yet.

- Adaptive tab labels use measured regular/bold font widths and a minimum 72 px cell (70 px visible tab). Full tooltip/title remains available. Conditional horizontal paging supports longer chains; overflow drag destinations are restricted to visible free modules, with sequential drops or Alt+Left/Right to move further.
- Numeric version remains 0.7.1; remove editor RC1 suffix only. No public release or tag.

## [0.7.0] — Phase 7 owner-approved integration (2026-12-02)

### Added
- Stereo compressor, transient shaper and three-band dynamics; per-band controls, peak/RMS detection, stereo linking, Dry/Wet, Solo/Mute, metering and expandable history.
- Selectable IIR/FIR crossover and experimental fixed-latency Live Switch; minimum latency and minimum phase default, all dynamics bypassed by default. Parameter IDs and plugin identity retained; host preparation required for latency-policy changes.
- Continuous telemetry across live phase changes; explicit pass-through for unsupported multiband configurations; hardened APVTS state restoration.

### Validation and limitations
- Previous local 7.4.1 Release: 165 subtests / 28,588 checks / 118 official EBU comparisons, zero failures or skips. RC1 Build #63: Windows Release and Debug CRT suites passed (28,599 / 28,589 checks, one allowed external-fixture omission each); GCC compressor gate including ASan/UBSan and EBU preparer passed. The external EBU download failed HTTP 403. The owner subsequently ran the same Release executable against the original hash-verified corpus: 166 tests, 28,593 checks, 64/64 WAVs, 118/118 comparisons, zero failures or omissions. FL Studio visual smoke observed; owner subsequently reported host checks in order and approved integration. Detailed host measurements and independent verification remain open. See [RC1 validation record](docs/PHASE_7_RC1_VALIDATION.md) and [RC1 gate](docs/PHASE_7_RC1.md). No claim of transparent live switching, hard real-time performance, or certification.
- Numeric host version remains 0.7.0; editor RC1 suffix removed for owner-approved integration. RC1 numerical results predate this metadata-only change. No automatic tag or GitHub Release. FIR frequencies fixed; Live Switch remains opt-in and potentially expensive at 192 kHz. Experimental alternative mixers remain unlinked.

## [0.6.0] — Phase 6 (merged into main)

### Added
- Separate 8x limiter-grade peak detector, lookahead scheduler, release envelope, stereo linking and conservative finite-FIR streaming output guard.
- Live ceiling, release, link and lookahead; six warm aligned lookahead anchors with interpolation, fixed 20 ms reservation. Seven stable Phase 6 parameter IDs; state format remains v3; default limiter bypass.
- Pre-limiter gain (existing output_gain ID), drive, final trim before guard; aligned dry trim on local bypass, aligned unity global bypass. Final limiter anchor.
- Real 5 ms aligned peak/GR history, 1/3/10 s graph, freeze, measured master true-peak hold, eight factory response presets plus derived Custom.
- Independent C++/Python reference probes, finite reconstruction and simultaneous-control regressions, ASan/UBSan, history concurrency, allocation and editor tests.

### Changed
- Total fixed supported-rate latency 1416 + round(0.020 × Fs) samples, including bypass. Output trim is on the left panel; legacy output gain is in limiter view.
- Pixel-aligned ceiling band; preset selection protected against pending asynchronous notifications; exact quantized Release and APVTS lifecycle tests.

### Validation and limitations
- Build #51 (run 46503016290, commit 283934e649f77cf503c16b34003ccd8b248dcd34): Windows Release 132 registered tests, 24194 checks passed; Debug CRT 132 registered tests, 24195 checks passed, full MSVC CRT allocation hook coverage. Zero failures; one allowed missing external EBU fixture in each suite. Python EBU preparer 6 tests passed; original-file job skipped by design. VST3 artifact 15420215757; editor captures 15419923866. These are pre-version results, not tests of the v0.6.0 candidate.
- Linux audit #12 passed all standalone and sanitizer steps; Windows focused audit #5 passed 24194 checks. Owner FL Studio smoke screenshots at revision 305e9e0 show active limiting and -1.2 dBTP hold at -1 dBTP ceiling.
- No arbitrary continuous reconstruction, codec, EBU or real-time certification. Full DAW automation/export/PDC/CPU and cross-host checks remain open; versioned candidate CI and owner approval required. No merge/tag/public release. See [release record](docs/PHASE_6_RELEASE.md).

## [0.5.0] — Phase 5 (PR #3 merged with owner approval)

### Added
- Tube, Tape, Transformer and Clean mathematical saturation curves, drive, mix, character, intensity and output.
- Cascaded 129-tap halfband FIR x2/x4/x8, live factor selection through a bounded aligned-dry transition, fixed 112-sample host latency.
- 2 Hz DC rejection and optional bounded reference RMS Auto Gain, 50 ms live smoothing, calibrated startup on prepare/reset.
- Nine stable saturation parameter IDs, default bypass, state v3 compatibility, target transfer and H1-H9 harmonic preview.
- Independent C++/NumPy audit, standalone ASan/UBSan suites, Windows/Linux timing and paired ABBA workflow.

### Changed
- Mirrored polyphase FIR histories reduce sample storage by 25%; paired median case mean time improved 5.41% Windows / 18.25% Linux (isolated shared-runner measurements).
- Saturation preview uses nominal 60 Hz timer and cached reference basis; FFT overlap 75% for 8192–32768, 50% otherwise, actual-hop averaging.
- Explicit composite endpoints and representable float clamp; no mastering ceiling guarantee.

### Validation
- Pre-version Builds #44–#46 passed. #46: 120 tests per Windows suite, 21,743 Release / 21,744 Debug CRT checks, zero failures, one allowed external EBU omission each.
- Independent saturation audit: 864 cases, 1,769,472 samples, max error 1.5543122344752192e-15, no failures; 17,484 standalone sanitizer checks passed.
- Owner FL Studio smoke confirmation; no whole-plugin real-time certification, complete host profiling, full plugin sanitizer coverage or external EBU certification. True Peak detector limitations remain.
- Versioned CI passed; PR #3 merged with owner approval, Build #49 green. No tag/public release. See [release record](docs/PHASE_5_RELEASE.md).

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

