# Phase 6.3a — release envelope and stereo linking

Standalone scalar gain stage after the lookahead scheduler. No audio samples, detector integration, host parameters, VST3 behavior, latency or version changes. Phase 6.2a standalone audit #2 passed. Phase 6.2b aligned audio/detector integration remains to be implemented.

## Mathematical policy
Let c be a delayed scheduled cap in [0,1] per channel, and h the previous independent envelope. For release time constant T seconds and sample rate Fs, alpha = 1-exp(-1/(Fs*T)). If c <= h, set h=c immediately; otherwise h=h+alpha*(c-h), clamped to [0,c]. This preserves lookahead attack (no additional lag when gain falls) and makes recovery asymptotic. For constant c=1, after one time constant 63.2% of the linear gain deficit has recovered. This is not a dB-defined release time or an adaptive release model.

Let s=min(hL,hR) and link k in [0,1]. Output g[ch]=(1-k)*h[ch]+k*s. k=0 uses independent channels, k=1 uses exactly the same smaller gain for both. Partial link is applied after independent recovery, not fed back into independent envelope histories. Thus 0<=g[ch]<=h[ch]<=c[ch], including explicit finite-precision clamp. Full link preserves relative instantaneous sample gains but cannot prevent all stereo-image changes due to upstream processing. Independent history remains separate. Live link automation/smoothing is not implemented.

Configuration fixed at quiescent prepare: 44.1–192 kHz, release 5–2000 ms, link 0–1. Invalid configurations rejected without mutation. Nonfinite caps fail closed to zero, finite caps clamped. Reset starts at unity. Unprepared output fails closed. Alpha computed once with expm1 in prepare; process has bounded work, no allocation, locks, transcendentals or new delay. Frame provides two gains and two linear fractional reductions (1-g); GUI dB conversion/telemetry publication remains future work. Mono adapter may supply the same cap twice.

## Verification
54 configurations (six standard sample rates, three release times and three link values), 442,368 independent per-channel gain comparisons against Python decay recurrence, tolerance 2e-11. C++ checks exact attack/endpoints, analytical release, reset, bad parameters and cap constraints. Composition tests two lookahead schedulers and the envelope for 150,000 input frames (three link settings), with aligned delayed-cap assertions. Standalone optimized and ASan/UBSan CI pending. No claim of audio quality, host compatibility or true-peak ceiling based on scalar caps alone.

## Open gates
Align detector frames and original audio, derive scalar caps, choose fixed host delay and user parameter policy, evaluate output reconstruction after time-varying gain and downstream gain/order constraints. Define conservative bandwidth/estimator limitations and independently measure output, not merely input peaks. Release range, defaults, stereo-link semantics and GUI remain candidate decisions subject to later listening/host validation.

## Audit #3 verified
[Run 46450894941](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46450894941) passed optimized and ASan/UBSan 1,307,837 checks each, zero failures; 54 configurations / 442,368 independent per-channel gains, max error 3.436617310170753e-14, zero cap violations. Detector and scheduler reran successfully. Composite standalone candidate now described in LIMITER_ENGINE.md.
