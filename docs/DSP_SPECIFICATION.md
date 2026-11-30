# DSP specification and implementation constraints

Preserve the modular chain with anchored input/output gain, smooth bypass, persistent IDs and predictable latency. Consult ARCHITECTURE.md and MEASUREMENT.md for implemented behavior.

Phase 4 implemented: one-sided amplitude-calibrated windowed FFT, Hann/Hamming/Blackman-Harris/rectangular, 1024–32768, adaptive 50% (through 4096) / 75% (8192 and above) overlap in Phase 5.7 candidate. DC and Nyquist bins are not doubled. Label spectrum in amplitude-derived dBFS (temporal power averaging optional), not LUFS or PSD. Coherent gain corrects isolated bin-centred tones away from spectral edges; off-bin leakage and conjugate-image overlap remain. Independent L/R and paired PRE/POST; no stereo averaging of samples as an energy estimate. Correlation is normalized cross energy, not mean-subtracted Pearson; silence or one inactive channel has undefined correlation. Width = sqrt(side energy / (mid energy + side energy)), balance = right minus left in dB. Width is a measurement, not a stereo gain knob. Full-frame statistics; display-only octave smoothing and zoom, raw peak hold. FFT and display processing remain outside processBlock. Temporary audition is explicit, post-meter, dual mono, and nonpersistent. Stereo measurement must not change audio. See [ANALYSIS.md](ANALYSIS.md) for definitions and [PHASE_4_AUDIT.md](PHASE_4_AUDIT.md) for limits.

Later: independent saturation models Tube/Tape/Transformer/Clean, drive/mix/output/character, harmonic control, oversampling 2/4/8x and DC management; limiter with lookahead/ceiling/release/stereo link/oversampling, verified latency and no unsubstantiated true-peak guarantees; dynamics with knee/sidechain/transient shaping and phase-coherent multiband crossovers; eight-band dynamic EQ with response and dynamic controls; independent A/B states, latency-aligned delta and safe reference playback. Verify DSP against independent numerical implementations and representative musical signals.

Phase 5.1 standalone core: see [SATURATION.md](SATURATION.md) for fixed transfer curves, small-signal normalization, finite-input policy, measured harmonics and numerical reference. Oversampling, DC rejection, controls, latency, integration and sound evaluation are not implemented in this increment.

Phase 5.2 standalone x2/x4/x8 oversampling: see [SATURATION_OVERSAMPLING.md](SATURATION_OVERSAMPLING.md) for FIR specification, measured response and integer latency. No change to active signal path or host latency.

Phase 5.3 standalone controls and 20 ms gain-domain ramps: see [SATURATION_CONTROLS.md](SATURATION_CONTROLS.md). No active routing or automation IDs yet.

Phase 5.4 standalone DC blocker (2 Hz) and optional reference AC-RMS compensation (bounded +/-12 dB, 50 ms ramp): see [SATURATION_COMPENSATION.md](SATURATION_COMPENSATION.md). No active routing.

Phase 5.5a composite engine: fixed 112-sample aligned dry/wet latency, model and enable ramps; standalone only. See [SATURATION_ENGINE.md](SATURATION_ENGINE.md). Host registration and parameter persistence pending.

Phase 5.5b candidate: saturation module registered between anchored gains, defaults to bypass, fixed 112 samples reported at prepare, eight stable APVTS IDs. Factor selected on prepare only, reference gain not exposed. See [SATURATION_HOST.md](SATURATION_HOST.md).

Current v0.5.0 candidate supersedes the earlier standalone/prepare-only milestone notes: live x2/x4/x8, fixed 112 samples even in bypass, nine saturation IDs, optional reference RMS Auto Gain, 2 Hz DC blocker, theoretical GUI preview, mirrored polyphase FIR. No True Peak ceiling claim; see [SATURATION_HOST.md](SATURATION_HOST.md) and [PHASE_5_RELEASE.md](PHASE_5_RELEASE.md).

Phase 6.5b candidate: final limiter anchor after output gain, default bypass, 5 ms lookahead and fixed configuration within prepare. Existing saturation latency 112 plus limiter 1304+round(.005*Fs) samples at supported rates. No positive post-limiter master gain; global bypass and audition outside protection. Stable limiter_bypass ID. See LIMITER_HOST_REGISTRATION.md.

Phase 6.5c2 candidate: live release/link 20 ms coefficient ramps, per-input ceiling timeline and conservative variable guard budget. Fixed timing unchanged; no universal ideal reconstruction claim. See LIMITER_DYNAMIC_CONTROLS.md.

Phase 6.5c3 candidate supersedes the earlier 5 ms reservation: 20 ms fixed reserve, 0–20 ms automated control interpolating aligned anchor responses at 0/1/2/5/10/20 ms; total latency 1416+round(.020*Fs). No arbitrary-window equivalence or measured performance claim. See LIMITER_VARIABLE_LOOKAHEAD.md.

Phase 6.5c4 candidate: final trim is applied before wet guard and equivalently delayed on the local dry path, without applying drive or limiting to that path. Global bypass remains unity aligned. Final pre-monitor sample peak history includes actual master path; wet GR excludes trim. See LIMITER_ROUTING_TELEMETRY.md.

Phase 6 v0.6.0 candidate: registered final limiter with seven stable IDs, variable anchor lookahead, finite-FIR guard, aligned trim and wet telemetry, history/presets. Build #51 Release/Debug CRT passed pre-version. Existing meter remains separate; no arbitrary reconstruction or bypass/monitor ceiling guarantee. See PHASE_6_RELEASE.md and LIMITER_ROUTING_TELEMETRY.md.
