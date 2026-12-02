# Known technical debt

- True peak may underestimate near Nyquist (Codex observed residual -1.385 dB in a synthetic sweep); 192 kHz and above use sample peak. Resolve or establish conservative bounds before Phase 6 makes ceiling guarantees.
- Exact integrated gating uses a finite 65536-entry reserve, approximately 4.2 MB per instance; approximation is flagged after exhaustion. Validate long sessions and memory scaling.
- EBU download returns HTTP 403 from hosted runners. Local original-corpus audit passed 118 comparisons on 64 WAVs for the corrected DSP; six files outside that audit scope. Full external Windows validation remains separate.
- Windows Release allocation tracking is partial; Debug CRT and Linux tracking have different coverage. Tests are evidence only for exercised scenarios.
- Preserve the Phase 2 documented reorder transition through dry audio and evaluate audibility/latency when real processors are introduced.
- Phase 4 Build #24 passed both routine Windows suites; owner observed operation in FL Studio. Version-bump CI (#25/#26) passed and owner approved merge; v0.4.0 consolidated. See [audit](PHASE_4_AUDIT.md) and [release gate](PHASE_4_RELEASE.md).
- FFT edge-bin amplitude caveat (especially Blackman-Harris); no PSD or calibrated band-level claim. Full GUI CPU, high-rate maximum-size BOTH/averaging performance, multi-instance RAM and long-session profiling remain unmeasured on Windows. The worker currently also runs with the editor hidden and during offline renders.
- Host-declared offline audition guard tested in automated scenarios and observed in FL Studio; real-time exports and other host lifecycle behavior are not universally detectable. Select Stereo before export. REAPER/Ableton host verification and pluginval/validator coverage remain open.
- Full-plugin sanitizers, broader lifecycle/concurrent state tests, malformed-state fuzzing and third-party dependency/security review remain open; the isolated transfer sanitizer results do not cover the whole plugin.
- FIR tail measurement for finite files, LRA histogram quantization and nonstandard rates remain documented in MEASUREMENT.md.

- Phase 5.1 curves are memoryless fixed mathematical models, not physical analog emulations. Tube produces DC, all curves produce harmonics that may alias, some can exceed unity. Oversampling/filter latency, DC rejection, smooth controls/model changes, gain compensation, dry/wet alignment and actual module/host performance remain pending. Do not route the raw kernel into the master yet. See SATURATION.md.

- Phase 5.2 standalone oversampling is implemented; selected-bin evidence is not a broadband alias guarantee. Full rate/frequency/amplitude matrix, CPU profiling, active latency reporting, switching and dry/wet alignment remain pending. See SATURATION_OVERSAMPLING.md.

- Phase 5.3 standalone controls implemented; coherent APVTS target transport, shared base/high-rate control timing, smooth model/factor transitions, wet/dry alignment, DC management and actual CPU/automation/host tests remain pending. See SATURATION_CONTROLS.md.

- Phase 5.4 standalone DC and reference gain primitives implemented. IIR phase/tail and dry/wet interaction, off-thread calibration scheduling/publication, stale gain policy, integrated performance and host validation remain open. No automatic LUFS normalization or ceiling guarantee. See SATURATION_COMPENSATION.md.

- Phase 5.5a composes saturation primitives but does not register them in the plugin. Fixed latency 112 samples requires explicit processor regression changes; live factor switching, automation alignment, calibration scheduling, CPU and host tests remain open. See SATURATION_ENGINE.md.

- Phase 5.5b host candidate uses fixed 112-sample latency even when bypassed. Oversampling is selected at prepare, not live; host UI may show requested rather than active factor until prepare. Reference compensation intentionally remains unexposed; no off-thread publication policy yet. Independent APVTS reads are block-boundary targets, not atomic multi-parameter transactions or sample-accurate automation. Full regression/host/tail/CPU tests pending.

- Phase 5.6 preview is a static reference calculation, not actual output harmonics. UI render/control CI and manual accessibility/host review pending. Live factor switching, actual-factor display, reference gain scheduling/publication, full CPU and tail validation remain open.

- Phase 5.7 audit increment addresses active/requested factor display, harmonic axes and extreme composite output conversion. Live factor switching, reference compensation scheduling, full CPU and tail/host validation remain outstanding. Extreme float-range clamp is numerical protection only, not a mastering limiter; upstream/downstream gain stages may still overflow extreme signals.

- Adaptive large-window overlap doubles nominal analysis publications and may increase worker CPU/drop risk; profile PRE/POST, all rates, x8 saturation and multiple instances before further increases. No measured improvement yet. Large FFT retains intrinsic window duration.

- Live oversampling candidate uses brief dry detour, not simultaneous wet crossfade; audible transparency during factor change, DC settling, rapid requests, offline behavior and CPU remain to be tested. Reference compensation still not exposed. Historical prepare-only documentation superseded by candidate note in SATURATION_HOST.md.

- Auto Gain candidate supersedes prior unexposed compensation notes: fixed reference RMS lookup, not dynamic programme normalization. Startup table cost, CPU under automation, offline/host testing and actual musical loudness comparison remain pending. Compensation capped +/-12 dB and may increase peaks.

- Performance harness added (PERFORMANCE.md); actual runner measurements and concurrent DAW/GUI/multi-instance measurements remain pending. Warm bypass optimization deferred until evidence and regressions support it.

- Baseline #1 confirms high-rate x8 automation is costly on shared runners. Polyphase ring candidate requires regression and repeat benchmark. Warm bypass optimization and simultaneous host/GUI/FFT profiling remain open.

- Separate-run FIR timings are mixed; same-runner ABBA comparison added. Full regression, actual host CPU/drop behavior and wider alias validation remain open. No speedup claim or merge until evidence.

- Paired timing supports retaining FIR optimization (5.41%/18.25% median case-time reduction on Windows/Linux), subject to full regression. High-rate worst cases, one analysis over-budget observation, and actual concurrent host CPU remain caveats. Auto Gain startup correction and tail regression pending CI.

- Consolidated Phase 5 release gate now in PHASE_5_RELEASE_GATE.md; expanded independent sweep and standalone ASan/UBSan pending. Full plugin/thread/host sanitization and concurrent DAW profiling remain separate. Historical notes above record limitations at earlier increments; consult gate for current status.

## Current Phase 5 closeout status
The historical Phase 5 pending notes above are superseded for the implemented functionality by PHASE_5_RELEASE_GATE.md and PHASE_5_RELEASE.md. Builds #44–#46 and independent/standalone sanitizer audit passed. Remaining: full concurrent host CPU/drop/RAM profiling, cross-host and validator tests, full-plugin sanitizers/fuzzing, external EBU Windows run, broader alias/listening evidence and extreme gain overflow outside saturation. True Peak correction is prerequisite to Phase 6 ceiling claims. Versioned candidate CI and approval pending.

## Phase 6.1
Experimental separate fixed-8x detector candidate, long 2x first stage and short 4x second stage; legacy meter unchanged. Selected normalized tone-bank simulation improves prior error, but closer-to-Nyquist stress still fails tight bounds. See LIMITER_PEAK_DETECTOR.md. Cost, arbitrary-signal error bounds, limiter output verification and full integration remain open.

- Phase 6.1 standalone audit passed; finite FIR edge error persists. Phase 6.2a adds an independent scalar-cap scheduler (not an output True Peak bound). Need output reconstruction/ceiling policy, release/link, detector alignment, cost and host integration. See LOOKAHEAD_GAIN.md.

- Phase 6.2a scalar gain scheduler audit passed. Phase 6.3a adds release and stereo-link policy independently; no new latency. Configuration fixed at prepare; runtime automation and telemetry publication, aligned engine, reconstruction verification and CPU/host profiling remain open. See LIMITER_GAIN_ENVELOPE.md.

- Phase 6.3a release/link audit passed. Phase 6.2b composite input-peak engine implemented independently, with sample ceiling only; diagnostic remeasurement of actual output pending. Fixed host latency and output-constrained policy remain open. No presets or host parameters added. See LIMITER_ENGINE.md.

- Composite limiter audit #4 confirms scalar correctness but output peak excess up to +0.813 dB FIR. Offline guard candidate bounds finite FIR grid by absolute contribution budgets; substantial attenuation and additional latency/cost possible, full-record allocation explicitly not realtime. Ideal near-Nyquist error and FFT-grid excess remain open. See OUTPUT_PEAK_GUARD.md.

- Offline guard audit #5 passed on selected stimuli. Streaming candidate uses bounded slots and delay 2B+528, potentially high CPU and latency; benchmark pending, no runtime verifier or universal true-peak guarantee. No host integration. See STREAMING_OUTPUT_PEAK_GUARD.md.

- Streaming guard audit #6 passed but isolated high-rate cost is material. Sparse exact-zero pruning candidate does not change FIR coefficients, latency or arithmetic bound, or fix extreme-edge reconstruction error. Same-binary paired benchmark and regressions pending. No claim of speedup or host readiness before evidence.

- Audit #7 failed exact dense/sparse stage equality (193 mismatches); isolated local GCC/Clang reproduction passed, root cause not proven. Shared arithmetic kernel corrective candidate pending full regression and benchmark. Integration blocked until correctness is green.

- Audit #8 corrective shared kernel passed exact equality and sanitizer checks; original root cause unproven. Guarded composite candidate awaits performance/output gate; no host parameter automation, fixed PDC policy or universal continuous peak guarantee. See GUARDED_LIMITER_ENGINE.md.

- Audit #9 guarded composition passed finite FIR gate; FFT32x exceeds internal target by up to .084896 dB, but not requested ceiling on tested stimuli. Host adapter candidate uses final anchor after output gain; warm bypass/transition/monitor audition are outside protection. Full host registration, live parameters, fixed latency, independent edge tests and combined CPU remain open.

- Phase 6.5a host adapter passed Windows Release; 6.5b registered candidate changes total latency even while bypassed. Warm bypass cost, live controls, unsupported format visibility, gain reduction telemetry, host PDC and cross-host verification remain open. No ceiling claim during bypass/routing/audition or for arbitrary continuous reconstruction. See LIMITER_HOST_REGISTRATION.md.

- Phase 6.5c1: history is wet candidate path only, not actual output during bypass/transition. Drive and trim live with smoothed gain; trim before guard, excluded from attenuation telemetry. Ceiling/release/link/lookahead live controls, readiness and actual bypass status, GUI, independent trim automation and concurrency validation pending. Manual CI; no new compiled artifact yet.

- Phase 6.5c2: dynamic ceiling uses min target per overlapping component support, potentially conservative near rapid changes. Request follows input-to-output latency. No independently measured dynamic FFT reconstruction, modulation quality or combined CPU yet. Lookahead still fixed 5 ms, actual bypass status and GUI pending; validate 6.5c1/c2 before release.

- Phase 6.5c3: warm lookahead bank trades memory and CPU for stable PDC, 0–20 ms parameter interpolates anchor responses (not exact arbitrary window), full 20 ms latency even bypassed. Measure combined CPU and memory at all rates and listening during changes; consider alternative quality/latency policy only after evidence. No verified current binary yet.

- Phase 6.5c4: trim now persists through local bypass, not global bypass; guard inactive during local dry/mix and global routing. Actual master peaks pre-monitor are separate from wet gain telemetry; flags mark entire segments conservatively and FIR settling. Unsupported formats still passthrough (no trim). UI must hide/label internal GR during inactive bins; stale audio on host stop requires UI indication. No validation yet.

- Phase 6.5c local partial audit: no failures in tested scheduler/envelope/history/combined DSP; isolated variable engine mean up to 41.1219% callback budget at 192 kHz and fixed path one over-budget block. Full JUCE integration and DAW performance remain unverified. No new Actions run. See LIMITER_LOCAL_AUDIT.md.

- Phase 6.6a GUI candidate uncompiled. Meter uses sample peaks, not true peak; GR only for recent fully wet bins. First snapshot held until subsequent advance, stale cutoff 500 ms, timer nominal 60 Hz. No scrolling history or presets yet. Need offscreen and real DAW checks, plus consolidated 6.5c host validation.

- Phase 6.6b: graph shows 5 ms sample-peak envelopes, not raw waveform or reconstructed TP timeline; window GR maxima wet-only, mixed columns shaded. True peak hold from existing master meter, not guarantee of ceiling. Freeze is graph-only and editor-local. Actual GUI render, timer cost, host tests and screenshot review remain pending. No new CI.

- Phase 6.6c: preset values are listening-test candidates, not loudness compliance targets. Host notifications are sequential; automation may override individual values, and no atomic four-parameter transaction is promised. No DSP or state version changes. Full JUCE tests and DAW audition remain pending.

- Phase 6.7a: static preset selection race mitigation (timer must not erase a selection before onChange), uncompiled; added deterministic regression. Focused Windows workflow now collects actual editor screenshots. Need verify real message-loop behavior and screenshot layout. Remaining validation gate in PHASE_6_VALIDATION_GATE.md.

- Phase 6.7c: focused Linux #12 and Windows #5 passed; actual limiter screenshots at three sizes reviewed, owner FL Studio live smoke evidence obtained. Original +15.3 dBTP hold followed by -1.2 dBTP hold; historical origin/reset not verified. Remaining: full Debug CRT, external EBU corpus where available, DAW automation/export/PDC/CPU, other hosts and listening, documented DSP limitations. No release certification. See PHASE_6_VALIDATION_GATE.md.

- Phase 6.7d/e: Build #51 passed Release and full Debug CRT allocation tracking, no allocations detected in tested scenarios. Remaining host PDC measurement, automation, export, listening, CPU at supported rates, multiple instances/cross-host and official EBU corpus not closed; finite FIR protection is not universal true peak certification. Versioned CI and owner merge approval pending.

## Phase 7 RC1 closeout — remaining limitations
See [RC1 validation record](PHASE_7_RC1_VALIDATION.md). Build #63 Windows Release/Debug CRT, compressor ASan/UBSan and owner-run official Windows EBU tests passed. Remote official-archive staging still fails HTTP 403; do not mark the remote gate passed or redistribute the corpus. Final-tree strict Linux integration repeat, full-plugin sanitizers/fuzzing, REAPER, measured host PDC, session recall, automation, offline export and listening remain open. Live Switch stays opt-in experimental (5 ms crossfade, deep transient cancellation possible; high-rate callback budget misses); FIR fixed cutoffs; IIR/global-bypass phase interaction remains. True-peak finite-reconstruction, real-time and certification limits remain. No release or merge without owner approval.

Owner approved Phase 7 integration on 2026-12-02 after reporting checks in order. This does not close independent host measurements, final-tree Linux integration, full-plugin sanitizers, high-rate performance or remote EBU infrastructure. Retain all experimental labeling and safeguards.

## v0.7.1 navigation
Owner acceptance and Build #68 passed for the existing modules. Future overflow is tested by synthetic geometry, not an actual future module chain. Whole-tab paging, sequential drops and keyboard movement are implemented; edge autoscroll during drag remains deferred. No claim that all real-host paths or phase 7 technical debt are closed. Remote EBU infrastructure, full-plugin performance and independent validation remain open.
