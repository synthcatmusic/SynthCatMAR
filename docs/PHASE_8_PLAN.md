# Phase 8 — SMT Dynamic EQ: original engineering plan

**Scope superseded:** see [expanded competitive EQ and shared sidechain plan](PHASE_8_EXPANDED_PLAN.md). This historical baseline retains general engineering constraints; eight-band/no-external-sidechain limits are no longer the target.

Status: PROPOSED / planning only, 2026-12-02. Base: merged main v0.7.1, 4ffc2fea08b3d9b77ab667c726e7a2f572b6cffd (PR #6). Development branch feature/phase-8. SynthCat is the artist/brand; SynthCat Mastering Toolkit (SMT) is the product. Numeric version remains 0.7.1 until the integrated Phase 8 candidate is ready. This document specifies targets, not implemented or validated functionality.

## 1. Scope and priorities

Eight independent serial parametric bands, static and dynamic gain, minimum-phase causal IIR, no additional algorithmic latency, Stereo/L/R/M/S per band. Six initial shapes: bell, low shelf, high shelf, low pass, high pass, notch. Default all bands disabled and module bypassed. All bands individually editable and automatable, with stable IDs. Bell and shelves support dynamic gain; HP/LP/notch are static initially (dynamic frequency/Q is a separate problem). Initial HP/LP 12 dB/oct; steeper slopes and linear phase not promised for v0.8.0. No external sidechain, lookahead or automatic EQ in Phase 8. Retain dark/cyan identity; Phase 10 still owns major theme/localization.

Proposed ranges (freeze after independent core and listening tests):

| Control | Range / semantics |
|---|---|
| frequency | 20–20,000 Hz stored; active clamp min(20 kHz, 0.45 Fs), log scale; show actual clamped value |
| gain | -24..+24 dB static, default 0; applies to bell/shelves only |
| Q | 0.1..20, default ~0.707 for HP/LP, 1 for bell/notch; no invalid shelf Q interpretation |
| shelf slope S | 0.1..1, default 1; monotonic RBJ shelf convention, separate from Q |
| type | Bell, Low Shelf, High Shelf, Low Pass, High Pass, Notch |
| channel | Stereo (linked), Left, Right, Mid, Side |
| dynamic enable | false; meaningful only for bell/shelves |
| signed range | -18..+18 dB, default -6 dB; clamp actual dynamic gain and effective static+dynamic gain to supported +/-24 dB |
| threshold | -80..0 dBFS, default -24 |
| ratio | 1..20 :1, default 2:1 |
| attack | 0.1..500 ms, default 20 ms |
| release | 5..2000 ms, default 150 ms |
| detector | Peak / RMS, default RMS |

Dynamic law first increment: above-threshold gain correction, hard knee as reference, no below-threshold modes initially. For detector level L, threshold T, ratio R, signed range D: target = sign(D)*min(abs(D), max(0,L-T)*(1-1/R)). Smooth gain in dB with attack when magnitude increases, release when it decreases. Define coefficient exp(-1/(Fs*tau)) (63.2% step in tau), handle sign reversals explicitly. Detector peak = rectified band signal; RMS = square/average/root with explicit calibrated time constant (initial proposal 10 ms exponential mean square). Threshold is band-local dBFS, not LUFS. Document level convention (peak vs RMS, sine 3.01 dB distinction). Bell detector bandpass normalized at centre; shelf detector low/high pass with documented bandwidth and gain calibration. Detector input is local band input before its filter, so earlier bands can affect later detectors; no self-feedback from that band's own gain. Stereo uses shared gain from max channel detector level; L/R use only targeted channel, M/S use corresponding component. No artificial makeup or automatic normalization.

## 2. Static DSP and time variation

First build a JUCE-independent C++17 core. Evaluate topology-preserving state-variable realization against independently implemented RBJ bilinear biquad reference (double-precision Python/NumPy/SciPy complex response, impulse, stepped sine). References: W3C Audio EQ Cookbook https://www.w3.org/TR/audio-eq-cookbook/ ; TPT SVF overview https://cycfi.github.io/q/q/v1.6/reference/resonant/svf.html . Derive equivalence for each shape and specify Q/shelf S convention; do not assume equivalence. If TPT cannot meet accuracy/CPU/stability gates, compare bounded stable alternatives before integrating.

No unconstrained coefficient interpolation. Smooth frequency in log domain, gain in dB, Q in log domain; use sample-clock ramps independent of host chunk length. Smooth only where needed; bounded control-rate recompute with measured approximation, avoid per-sample transcendental calls on eight bands at 192 kHz unless benchmark justifies. Propose 20 ms ordinary parameter ramps, test against discontinuities and dynamic attack/release interaction. Type/channel mode changes require explicitly tested state handoff or warm dual-lane crossfade; do not reinterpret existing state in another topology. Fixed allocation and bounded work; reset clears integrators/envelopes/telemetry without allocation; prevent denormals and invalid parameters. Stress extreme combinations, cascaded boosts, finite input/output, sweeps near Nyquist, rapidly changing targets. No hidden clipping/saturation as a stability workaround. Flat/no active bands and default module bypass must preserve original audio, including legacy projects; test exact identity where path permits. Zero extra algorithmic latency does not mean zero frequency-dependent phase shift/group delay.

M=(L+R)/2, S=(L-R)/2; inverse L=M+S, R=M-S. This matches current monitor convention. Per-band processing changes only selected component; no-op avoids unnecessary arithmetic. Mono: Stereo/L operate on mono; Right/Mid/Side unavailable (explicit UI and defined safe bypass), test state recall between layouts. Do not mix monitor audition with EQ routing. Mixed L/R and M/S filters do not commute in general; response visualization must not falsely multiply scalar magnitudes. Evaluate complex 2x2 transfer matrix in actual band order for frozen coefficients or label selected-path/band responses precisely. Dynamic response is instantaneous frozen-state approximation, not an LTI measurement of time-varying EQ.

## 3. SMT integration

Current chain: input_gain, saturation, compressor, transient_shaper, optional multiband, output_gain, limiter. Proposed fresh default: input_gain, dynamic_eq, saturation, compressor, transient_shaper, optional multiband, output_gain, limiter. Register dynamic_eq as Anchor::None; maintain input_gain First and output_gain + limiter Last. Existing registration repair appends missing free modules after the previously saved free order, so legacy projects naturally get EQ before output_gain rather than at the new-default first free position. Preserve relative order of every old module; EQ bypassed means unchanged sound. Explicitly test absent CHAIN vs saved CHAIN. Chain max 16 slots (uint64 4-bit entries); after EQ, 8 with multiband. Do not extend mailbox for this phase.

Use ProcessingModule contract: prepare may allocate; process/reset no allocation, locks, I/O or GUI; max chunk 2048; warm module bypass, fixed latency. Preserve actual processor latency at all existing supported rates and configurations. Append APVTS parameters after all existing ones with new version hint 8; retain all old IDs, choice order, ranges, defaults, hints and plugin code. Proposed IDs dynamic_eq_bypass and dynamic_eq_b1_enabled, dynamic_eq_b1_frequency_hz, etc through b8, stable English identifiers; freeze full manifest before host registration. Global bypass true, individual enabled false, dynamic false. Existing XML state v3 parser defaults missing parameters and repairs chain order; no schema bump unless new state data demonstrably required. Test old projects, malformed and future states, automation and restore. Avoid accidentally changing existing OFF/IIR/FIR/SELECTABLE schemas other than appended EQ IDs. Existing block-boundary APVTS sampling is not sample-accurate host automation; test smoothing and document limitation.

## 4. UI and telemetry

New draggable EQ tab (full DYNAMIC EQ, compact EQ) with existing NavigationTab / TabStripLayout. Preserve 880x560 minimum and 1800x1100 maximum, two mode footer buttons, original logo/left panel and fixed limiter. One log frequency graph, +/-24 dB initial y-axis, eight numbered nodes, per-band colour accents, selected band controls under graph. Drag f/gain, wheel or explicit Q input, keyboard/numeric edit, double-click reset or activate an unused band with an explicit gesture; no hidden edits to unrelated bands. Type-specific controls disable/hide irrelevant values without deleting saved parameters. Bypass and dynamic status clearly labelled, static and effective gain curves distinguishable, gain reduction/boost readouts and stale data indication. No processor state mutation from paint. Use actual screenshots from JUCE and owner FL Studio/REAPER acceptance.

Existing AnalysisWorker PRE/POST capture surrounds the whole chain, not EQ. If graph overlays local PRE/POST, implement dedicated paired bounded capture immediately around the module's wet processing, clearly label internal wet data vs bypass/master output. Reuse tested worker/FFT primitives where valid; do not share single-reader snapshot across concurrent readers, do not mislabel whole-chain spectra as EQ-local. Capture only when requested, lifecycle/overflow handling, dropped samples/invalid frames explicit. Off-thread spectrum and cached paths, UI reads bounded snapshots; no audio-thread FFT or UI locks. Publish small actual dynamic-gain snapshots (per band, route/mode, validity, revision), freeze response calculation on GUI thread. Measure redraw/update cost, especially during resize, drag and hidden editor. Local overlay can be deferred to its own gate rather than compromise audio CPU.

## 5. Delivery gates

| Increment | Deliverable | Gate |
|---|---|---|
| 8.1 | Standalone static filters and response reference | Six shapes, endpoints/centre, independent Python response, impulse stability, unity, invalid inputs |
| 8.2 | Time-varying control and eight-band engine | Stable interpolation, shape/channel transitions, mono/stereo, M/S invariants, arbitrary block partitions, soak and sanitizers |
| 8.3 | Dynamic per-band detector and envelope | Independent level/gain law, attack/release timing, caps, routing/link, band interaction, combined extremes |
| 8.4 | JUCE module and APVTS | Frozen IDs/defaults; zero added PDC, warm bypass, reorder, old state migration, all factory modes, allocation tests |
| 8.5 | Graph, controls, adaptive tab and telemetry | Actual node control gestures, response accuracy, stale status, screenshots at minimum/default/large sizes |
| 8.6 | EQ-local PRE/POST spectrum and performance | Capture continuity, worker lifecycle, latency labeling, no races, CPU and rendering benchmark |
| 8.7 | Full audit and v0.8.0-RC1 | Windows Release/Debug CRT, local strict EBU where available, Linux tests, FL Studio/REAPER, owner review and explicit merge approval |

Suggested acceptance targets, refine against independently computed results before implementing: static response error <=0.01 dB where reference magnitude >-80 dB (deep nulls use absolute complex error); centre gain <=0.01 dB; envelope timing within one sample for the defined ideal recurrence or explicitly measured detector settling; block partition equivalence for identical sample-clock control events (define tolerance before tests); no nonfinite outputs for bounded documented input/parameter stress; no allocations after prepare in covered scenarios. ASan/UBSan for standalone core; add thread sanitizer where supported for telemetry. Do not loosen a failed test to force acceptance. For CPU: baseline same machine/build, EQ off/default, 8 static, 8 dynamic, mixed routes, GUI hidden/visible; 44.1/48/88.2/96/176.4/192 kHz, block sizes 64/128/256/512/2048 and varied sizes. Report mean/p95/p99/max callback budget and overruns, not just averages; aim for no new real-time deadline regressions in default supported configurations, disclose hardware and inherited experimental Live Switch misses. No universal real-time guarantee. EBU archive remains external; do not redistribute.

Run standalone local focused checks before spending Actions minutes. Full Windows gates at integration and RC; final metadata tree separate evidence. No automatic release/tag or merge. Prior technical debt remains, including near-Nyquist true peak caveat, remote EBU HTTP 403, partial Release allocation coverage, routing through aligned dry, cross-page tab drag autoscroll, independent host/PDC and performance validation.

Next concrete implementation: 8.1 only, no APVTS, host registration or editor changes. User has requested planning, not implementation yet.
