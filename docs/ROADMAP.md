# Development roadmap

Phase 7 v0.7.0 integration approved by owner for PR #5 on 2026-12-02; subsequent development starts from the actual merged main revision. Development is incremental; a phase is complete only after implementation, review and appropriate tests. Later scope is planned, not a claim of implementation.

| Phase | Scope | Current status |
|---|---|---|
| 1 | JUCE/CMake/VST3 skeleton | Consolidated |
| 2 | Modular DSP routing, gain, bypass, state, latency | Consolidated |
| 3 | Loudness, LRA, RMS, peaks, clipping, history | Consolidated with documented limitations |
| 4 | Spectrum FFT and stereo analysis | Consolidated v0.4.0; Builds #25/#26 passed |
| 5 | Four saturation models and oversampling | Consolidated v0.5.0; Builds #47/#48/#49 passed |
| 6 | Lookahead true-peak limiter | 6.7d/e: implemented; Build #51 Release/Debug passed; v0.6.0 candidate under review; remaining DAW checks open |
| 7 | Compressor, transient shaper, three-band dynamics | v0.7.0: owner-approved integration; RC1 Windows and local EBU passed |
| 7.1 | Reorderable/adaptive tabs and two-mode navigation | Owner-approved; Build #68 passed |
| 8 | 24-band competitive dynamic/spectral EQ and shared sidechain | 8.0a standalone history implemented; see [expanded plan](PHASE_8_EXPANDED_PLAN.md) |
| 9 | Reference playback, A/B, delta | Planned |
| 10 | Premium Frutiger Aero UI and runtime localization | Planned |
| 11 | Presets and analysis-only mastering assistant | Planned |
| 12 | Validation, optimization and release readiness | Planned |

## Phase 4 delivery sequence
1. Independent FFT and stereo measurement core, calibration tests.
2. Bounded pre/post audio transport, continuous frame assembly, worker ownership and lifecycle.
3. Spectrum display, logarithmic frequency axis 20 Hz–20 kHz (limited by Nyquist), FFT size selection 1024–32768, windowing, smoothing/averaging and peak hold.
4. Stereo L/R spectrum, vectorscope, correlation, width, balance and explicitly routed mid/side monitoring. Read-only default; monitoring must be explicit and reversible.
5. Concurrency/allocation/host validation, documentation and owner review. Version candidate prepared after Build #24; merge only with owner approval and candidate CI.

## Phase 5 (v0.5.0 integration candidate; bypassed by default)
1. Four distinct analog-inspired mathematical models: Tube, Tape, Transformer and Clean; standalone implementation and local validation complete; Build #29 passed. See [SATURATION.md](SATURATION.md).
2. Oversampling x2/x4/x8; standalone FIR core and selected alias/response tests complete; Build #30 passed. See [SATURATION_OVERSAMPLING.md](SATURATION_OVERSAMPLING.md).
3. Drive, mix, character, harmonic intensity and output controls; standalone smoothing and transfer semantics implemented; Build #31 passed. See [SATURATION_CONTROLS.md](SATURATION_CONTROLS.md).
4. DC management and documented gain compensation; standalone primitives and tests implemented; Build #32 passed. See [SATURATION_COMPENSATION.md](SATURATION_COMPENSATION.md).
5. Integrate with stable IDs, bypass, latency and dry/wet alignment; 5.5a composite engine implemented; 5.5b host registration and latency-aware regression updates; Builds #33/#34 passed and owner reported successful FL Studio smoke use. See [SATURATION_ENGINE.md](SATURATION_ENGINE.md). No hidden gain or clipping guarantees.
6. Saturation view with nine real APVTS controls including Auto Gain and static target transfer/harmonic preview implemented; Build #35 passed; owner screenshot confirms panel in FL Studio.
7. Independent DSP reference, block/rate/allocation tests, listening and host checks; v0.5.0 only after review. True Peak limitations remain a prerequisite for Phase 6 ceiling claims.

Phase 5 closeout: independent audit and standalone sanitizer suites passed; owner reported successful FL Studio operation/export. See [PHASE_5_RELEASE.md](PHASE_5_RELEASE.md). Versioned CI and explicit approval are required before merge. Phase 6 starts from the actual approved merge commit.

## Phase 6 proposed sequence
1. Characterize legacy meter error and validate a separate limiter-grade detector candidate.
2. Lookahead gain scheduler and independent ceiling/error reference.
3. Release envelope, stereo linking and gain-reduction telemetry.
4. Verify output reconstruction and ceiling policy, including post-gain/order constraints.
5. Host integration, state, fixed latency, bypass and controls; then GUI.
6. Full numerical, allocation, performance and host validation before v0.6.0. No claim of arbitrary-signal peak guarantees.

Phase 6.4b streaming guard equivalence audit #6 passed; isolated cost substantial at high rates. Phase 6.4c exact-zero FIR pruning candidate adds paired same-runner performance and exact dense/sparse equality tests. No host integration until reviewed.

Phase 6.5a adapter audit #1 and DSP #10 passed. Phase 6.5b registers limiter at final anchor, bypass true, with rate-dependent fixed delay 1416+round(.005*Fs) including saturation at supported rates. Candidate Windows Release tests and VST3 artifact pending; no merge/version bump.

Phase 6.5b Windows/DSP audits passed. Phase 6.5c1 adds drive/trim, real aligned wet-history publication and host test candidates. Manual CI during current quota constraint. Remaining ceiling/release/link/lookahead controls, actual UI and host tests staged separately.

Phase 6.5c2 candidate adds live Ceiling/Release/Stereo Link, preserving fixed PDC. Next: configurable lookahead policy, explicit active/bypass status and aligned telemetry, GUI and validation. Both focused workflows remain manual.

Phase 6.5c3: live lookahead candidate interpolates six warm, delay-aligned windows (0/1/2/5/10/20 ms), with fixed 20 ms reserve and 20 ms control ramp. Total supported-rate delay 1416+round(.020*Fs), including saturation; new latency supersedes earlier 5 ms reserve. All six controls registered, tests pending. See LIMITER_VARIABLE_LOOKAHEAD.md.

Phase 6.5c4 candidate: Output Trim persists through local limiter bypass, global bypass still transparent; aligned real master peaks plus separately identified wet gain/ceiling telemetry. No new parameter IDs or latency changes. GUI and combined validation pending.

Phase 6.5c local partial DSP gate passes tested subsets; simultaneous-control FIR and history concurrency evidence recorded in LIMITER_LOCAL_AUDIT.md. Full manual Linux/Windows integration gates remain before UI/release claims.

Phase 6.6a candidate: APVTS limiter panel and gain control relocation, real last-bin peak/GR readings, exclusive navigation. Development proceeds while consolidated host validation remains pending; 6.6b scrolling graph next.

Phase 6.6b candidate implements scrolling limiter history, time zoom, freeze, aligned ceiling and GR and existing true-peak hold. Standalone display aggregation locally passed; JUCE rendering pending. Next 6.6c module presets.

Phase 6.6c candidate adds eight limiter factory response presets with APVTS matching and host gestures. Standalone model passes local tests. Feature implementation complete for current Phase 6 scope; consolidated Linux/Windows, DAW, screenshots and release audit still pending. Global/user presets remain Phase 11.

Phase 6.7a: local exact-blob regression repeated successfully, focused Windows screenshots enabled, pending asynchronous preset selection protected. Manual Linux and Windows audits, Debug CRT, host listening/PDC and release readiness remain pending. No version bump or merge.

Phase 6.7c: focused Linux #12 and Windows #5 green (24194 checks, zero failures, one expected EBU omission), VST3 and screenshots reviewed. Owner FL Studio screenshots show active Smooth limiter and -1.2 dBTP hold at -1 dBTP ceiling; partial host smoke evidence only. Full integration/Debug CRT next, followed by remaining host validation and version/PR. See PHASE_6_VALIDATION_GATE.md.

Phase 6.7d/e: Build #51 (run 46503016290, commit 283934e649f77cf503c16b34003ccd8b248dcd34): Windows Release 132 registered tests, 24194 checks passed; Debug CRT 132 registered tests, 24195 checks passed, full MSVC CRT allocation hook coverage. Zero failures; one allowed missing external EBU fixture in each suite. Python EBU preparer 6 tests passed; original-file job skipped by design. VST3 artifact 15420215757; editor captures 15419923866. These are pre-version results, not tests of the v0.6.0 candidate. Version 0.6.0 candidate prepared; draft PR and candidate CI, remaining DAW checks and explicit owner approval before merge. Phase 7 starts from approved main merge, not before.

## Phase 7 RC1 closeout (2026-12-02)
Build #63 at `a6be1d1`: Windows Release/Debug CRT and Linux compressor/reference/sanitizer jobs passed. The official EBU download job failed HTTP 403, not measurement. The owner ran the Build #63 Release executable with the original verified archive on Windows: 166 tests, 28,593 checks, 118/118 official comparisons, no failures or skips. FL Studio visual smoke at the same revision recorded. See [RC1 validation record](PHASE_7_RC1_VALIDATION.md). Remaining: REAPER, host PDC, recall/automation/export/listening and performance review; explicit owner approval before any merge. No public release or tag. Planned later scope in the roadmap table is unchanged.

## Phase 7 integration approval
Owner reported checks in order and explicitly approved fusion on 2026-12-02. Final editor suffix removed; DSP and parameter identities unchanged. Record the actual merge revision from GitHub PR #5. Phase 8 remains planned; no automatic release or tag. Detailed host evidence and remaining technical limitations are tracked in PHASE_7_RC1_VALIDATION.md and TECHNICAL_DEBT.md.

## v0.7.1 integration approval
2026-12-02: owner reported all DAW checks passed and explicitly approved consolidation and merge. Build #68 (c5c1317) passed Windows Release/Debug and focused compressor/preparer gates. Phase 8 remains planned until actual merge is verified. No public release/tag.


Phase 8 planning base: actual merged v0.7.1 main `4ffc2fe` (PR #6). See PHASE_8_PLAN.md for proposed scope, staged validation and compatibility requirements. Planning only; no DSP, parameter or version changes.


Phase 8 scope expanded after owner discussion: shared sidechain first, 24 bands and competitive EQ feature research. 8.0a standalone history validated locally; bus integration, detector integration and full JUCE validation remain pending.


Phase 8.0b candidate: optional sidechain bus and opt-in active-order-aligned history integration implemented on feature/phase-8. Existing modules retain original DSP; native JUCE integration tests and Windows CI pending. Phase 8.0c detector integration follows host/bus validation.


8.0b Build #71 passed Windows and focused checks. 8.0c1 candidate: broadband compressor INTERNAL/PRE/EXTERNAL, source automation/recall, 20 ms detector-magnitude transition. Await CI and real DAW; multiband sidechain 8.0c2 separate. No version bump/merge.


Phase 8.0c2 candidate consolidated: independent multiband detector sources, fixed/dual-phase routing, append-only APVTS and panel controls. Local standalone audit complete; native build, real-host/PDC and performance still pending. No version bump or merge.


Phase 8.11 planning: owner approved the 16 FineQ workflow features, unified spectral-band workflow and staged validation. See [FineQ workflow parity](PHASE_8_11_FINEQ_WORKFLOW.md). Preset-ready latency candidate `108db31` is pending validation; dynamic host PDC remains research. Documentation only; no version bump or merge.
