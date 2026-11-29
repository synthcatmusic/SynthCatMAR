# Phase 5 audit — first hardening increment

Baseline: 145fd7742ff4, Build #35 successful. Owner screenshot in FL Studio shows the saturation editor and 112-sample host latency. This is a visual/owner smoke check, not an exhaustive listening or host audit.

Review: all four curves, fixed-factor FIR, controls, DC/compensation, composite engine, APVTS adapter, editor and existing tests inspected. Verified source-level issues:
- Requested factor may differ from actual prepared factor. Publish selected factor via processor-owned lock-free atomic, clear on release; editor labels actual and pending separately. Selection remains prepare-only.
- Harmonic bars lacked numerical axis labels; add 0/-50/-100 dBc. Transfer plot scale includes endpoints to avoid clipping asymmetric Tube curve. Preview remains static.
- Composite output used dry + active*(mixed-dry), losing small fully wet results for extremely large finite dry values. Explicit endpoint and weighted interpolation fix cancellation. Bound final float conversion to representable range, not to full scale. Does not fix upstream/downstream gain overflow or act as limiter.

Validation added: 72 combinations (six base rates, three factors, four models), finite output, partition equality and silent other channel; extreme finite two regressions; prepared factor vs changed request and release lifecycle; editor factor status. New tests not yet run locally, CI pending. Existing Build #35 does not validate these changes.

Release gates still open: new CI, DAW checks including factor reprepare and automation, reference compensation integration or explicit scope deferral, live switching policy, CPU profiling particularly warm bypass and x8/192 kHz, rate/frequency/amplitude alias matrix, state and tail tests. No v0.5.0 release or merge. Preserve main.

## Owner feedback: lag while turning saturation knobs
Source confirms the previous refresh was driven by the editor's 4 Hz timer (250 ms nominal interval). Dedicated nominal 60 Hz preview scheduling (about 16-17 ms), cached DFT basis and transfer points, plot-only invalidation and hidden-tab stop/hidden-editor guard implemented. Existing audio smoothing remains 20 ms; not an audio-latency fix. Offscreen tests check timer interval and lifecycle, not wall-clock GUI responsiveness. CI and FL Studio retest pending.

## Spectrum responsiveness feedback
At 44.1 kHz, N=32768 requires 743 ms of contiguous audio and the previous N/2 hop publishes every 372 ms. GUI already polls at 25 Hz. Candidate uses N/4 hop for N>=8192, N/2 otherwise; max-window publication every 186 ms nominally, same bin spacing and calibration. Power averaging alpha derives from actual hop, preserving its 150 ms time constant. GUI footer reports selected overlap; no interpolated or fabricated spectra. Worker FFT cost at large sizes can approximately double; CPU/drop behavior and host responsiveness pending. Tests added for all six publication cadences, overlapped calibration and large-window smoothing. Not run locally; CI pending. No audio-chain latency change.

## Live oversampling response to owner feedback
Candidate introduces bounded audio-thread factor transition via aligned dry, 20 ms down/up and 256-sample warm-up, without host reprepare or latency change. UI reports active/target and explains theoretical preview. No parameter IDs or defaults changed; factor remains nonautomatable. New tests cover six ordered factor pairs, stereo equality, partition invariance, zero-mix exactness, bounded reference-sine steps, rapid requests, host factor status and allocation coverage. Not run locally; CI and owner listening tests pending. Reference gain compensation remains a separate unresolved task.

## Auto Gain candidate
Build #39 passed; owner reported satisfactory live factor switching in FL Studio. Added optional wet-path reference RMS matching with immutable covariance table, GUI, state and no-editor processor test. Table construction at module instantiation (one-time shared cost); callback only evaluates fixed-size quadratic form, no background worker or blocking. 560 direct-reference comparisons plus invalid input check added; host reference sine, parameter/state and editor tests added. New tests not executed locally, CI pending. No claim of perceived loudness equivalence or output ceiling.

## Performance baseline infrastructure
Build #40 passed. Owner confirmed Auto Gain interface in FL Studio. Added standalone Windows/Linux Release benchmark of saturation and analysis assembly, including reference lookup, warm bypass, automation and deadline percentiles. See [PERFORMANCE.md](PERFORMANCE.md). No performance numbers until runs complete; no DSP changes.

Performance #1 passed both platforms. High-rate x8 automation dominates the displayed top rows. Candidate optimization changes only FIR ring storage/indexing, with legacy-stream comparisons. See PERFORMANCE.md. No release or merge; new CI pending.

Performance #2 passed on Windows/Linux, but mixed results from separate shared runners do not establish the FIR speedup. Added same-runner ABBA comparison with pinned baseline, full CSV and JSON outputs. Build #42 full regression still running; no production DSP changes, no release.

## Paired performance and preset startup audit
Paired benchmark #1 succeeded: median case mean elapsed time reduced 5.41% Windows, 18.25% Linux; see PERFORMANCE.md for regressions and outliers. Build #42 Debug CRT passed; Release still running at review. Source review found Auto Gain prepare initialized to unity even when the restored setting was enabled, causing an unnecessary startup ramp. Candidate initializes to the calibrated scalar when preparing/resetting; live 50 ms ramps unchanged. Added first-output checks at all factors and a restored-state processor test including DC tail decay. New checks not executed locally; CI required. Wider alias characterization, cross-host and concurrent host load remain open. No version bump or merge.

## Final review candidate
See [PHASE_5_RELEASE_GATE.md](PHASE_5_RELEASE_GATE.md) for the consolidated review matrix, verified evidence, remaining gates and limitations. New independent sweep and sanitizer jobs added; no production DSP changes. Build #44 pending at review.

## Closeout evidence
Builds #44–#46, Saturation Audit #1 and DSP Performance #6 passed. See [PHASE_5_RELEASE.md](PHASE_5_RELEASE.md) for numerical results and owner-reported FL Studio validation. Version metadata prepared; candidate CI and explicit merge approval pending.
