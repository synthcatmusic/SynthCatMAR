# Phase 7.3g1 — standalone multiband routing candidate

## Scope
This is an experimental, JUCE-independent adapter, NOT a registered ProcessingModule or a compiled VST3. It builds on the 7.3f8 research archive and the 7.3d2 compressor headers. Git blob hashes of CompressorCore.h, StereoCompressorCore.h, ThreeBandDynamicsCore.h and ThreeBandMixCore.h match the previously consolidated revision (120d730c571d6fd7453cad8253661b989dbc9abf, e837795392702a505a90f8a0355ed65a6c21f5be, 83b7c13a8ea162d451e7da4e7ccd42468535e6b3, 4422f67fa95140aea0d3889f32f8248c82b249d3). No upstream changes.

## Routing and ownership
* MinimumPhase uses the existing LR4 IIR crossover. The summed bands form the phase-matched dry reference (all-pass magnitude at static cutoffs, NOT a phase-linear or minimum-phase transfer for the entire summed path). LinearPhase uses the staggered dynamic FIR candidate with shared fade. The reference dry is the exact delayed sanitized input. Both paths use the same three independent stereo compressor cores, per-band mix, makeup, solo/mute and global mix. Neutral FIR and matched endpoints avoid reconstruction roundoff. Output saturates only at the representable float limit; this is not a limiter.
* Local bypass and zero wet share the phase-matched dry. Separate raw bypass ramps towards the sanitized original, aligned by the exact algorithmic delay. Both crossover and dynamics remain warm. Raw bypass endpoint is bit-exact for finite float input; NaN/Inf map to zero. A ramp is not a guarantee of artifact-free switching: raw IIR bypass can cancel against the all-pass reference. No claim of transparency during this fade. Do not expose this as an ordinary automated local bypass without further design/listening. The host's global dry crossfade must be evaluated separately.
* Mono duplicates the left-band values before detectors, not merely the input: the staggered FIR otherwise introduces tiny numerical differences at exact float rounding boundaries. Two equal output samples are now bit-identical; only one channel is written in mono block mode.
* All control setters except FIR submission are single audio-owner calls. FIR submission remains a single non-audio producer; reprepare/reset/mode changes are quiescent and require both owners stopped. No live phase-mode switching or new APVTS IDs. No worker lifecycle or host latency calls yet. Each prepare fixes the mode and latency; the caller must report the complete chain latency before resuming processing. IIR adds 0 samples, FIR adds round(0.020*Fs)+P. Bypass retains that delay. At 48 kHz P256 this is 1216 samples (25.333 ms), and at 192 kHz 4096 samples (21.333 ms). Existing other-module delays are not included. Do not attempt to alter reported latency from an audio callback. The archived PluginProcessor::prepareToPlay calls setLatencySamples(chain.getLatencySamples()); actual host reconfiguration and PDC remain unvalidated.
* FIR distant cutoff transitions still interpolate between banks and may exhibit a temporary plateau. The time-varying polynomial engines remain reference-only. Both IIR cutoff smoothing and FIR bank generation retain their original semantics.

## Reproduction
From archive root (GCC 14.2, C++17; scipy/numpy for phase audit):

```sh
mkdir -p logs-g1
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandRoutingStandalone.cpp -o /tmp/sc-routing
/tmp/sc-routing
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_TRACK_NEW -I. tools/reference/ThreeBandRoutingStandalone.cpp -o /tmp/sc-routing-alloc
/tmp/sc-routing-alloc
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. tools/reference/ThreeBandRoutingStandalone.cpp -o /tmp/sc-routing-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/sc-routing-san quick
python tools/reference/three_band_routing_phase_check.py
```

Optimized 10,536,508 checks (6 rates × 3 partitions × 2 channel counts × 2 modes; IIR ignores partition). Ordinary new/new[] positive control plus selected processing/reset windows: 13,710,149 checks, no monitored allocations; not all malloc, aligned allocations, or concurrent producer activity. ASan/UBSan quick subset: 516,086 checks, four configurations (48/192 kHz stereo P256 both modes), no diagnostics. Static oracle uses same crossover with independent mix algebra, not an independent end-to-end dynamics model. Maximum float error 2.77555756156e-17. Sample/block schedules include cutoff changes, compressor automation, mute/solo, mix, bypass, nonfinite sanitization and reset; no DAW or concurrent producer benchmark in this increment. Earlier regression caught mono mismatch caused by staggered numerical differences; fixed by copying left bands into right for mono. SciPy static LR4 independent response (18 configurations, 589824 frequency points): max magnitude error 1.0767720048932006e-11; default 48k raw half mix minimum -87.281 dB at 2669.88 Hz, matched neutral magnitude flat. This is a static transfer calculation, NOT measurement of a 20 ms fade or listening test.

## Next
Integrate experimental ProcessingModule with explicit local phase-matched bypass contract, preserve chain-level dry alignment, choose mode only on safe lifecycle boundary, add APVTS parameters with defaults/migration, and specify audition/export behavior. Compare full module CPU including detector cost and actual producer thread. Test Windows/DAW latency/PDC, mode change policy, global bypass switching, EBU and whole-plugin regression before any release. Do not promise gapless zero-latency switching between different latency modes. No Actions dispatch, PR, version bump or main change.
