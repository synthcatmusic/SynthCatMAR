# Phase 6.4b — bounded streaming output guard candidate

Audit #5 passed 162,236 checks in each optimized and sanitizer suite; 49,152 frames, maximum gain error 1.5543122344752192e-15, float audio exact against independent NumPy. Maximum finite FIR excess -0.20008668866024593 dB; maximum guarded periodic FFT32x excess -0.12618577781920765 dB, worst RMS change -1.2786526731391241 dB, on the selected 12 configurations. These are not ideal continuous peak guarantees.

## Streaming derivation
The existing offline algorithm decomposes x into triangular components centered at bB, each supported over [max(0,(b-1)B),(b+1)B). Its causal FIR contribution is fully covered by that interval plus a conservative 528 input samples of tail. Start a component at its left boundary, accumulate the per-channel/per-phase absolute contributions from all active components on every input frame, and update the maximum common budget for each active component. Finalize its scalar cap when its support plus tail ends. All future contributions start no earlier than their left boundary; causality ensures the budget for a completed time is final. Components after the end of a finite record are zero when the caller flushes with zeros. Cap b+1 is ready by (b+2)B+527; audio at bB can therefore be emitted at (b+2)B+528. Fixed guard delay D=2B+528.

Each component has preallocated interpolation state for up to two channels, with coefficients initialized at prepare. At most ceil((2B+528)/B) active components (7 at B=128, 5 at 256, 4 at 512, 3 at 1024); eight slots suffice. Sixteen cap slots avoid overwrite while delayed output uses the two neighboring caps. Startup silence is marked invalid; reset clears active flags and delay, and each component state is cleared on activation. No dynamic allocation, locks, I/O or transcendental calculations in process/reset by design. Nonfinite audio is replaced by zero. No per-block callback API, host latency policy or automation yet. Configured ceiling must be in [0.01,1], margin 0..3 dB, B in {128,256,512,1024}; all configuration is fixed at prepare. Finite streams require D zero input frames to recover their original-length delayed output, and independent FIR remeasurement requires an additional 528 zeros on that output.

| B | D samples | D ms at 48 kHz | Worst active components | Worst fractional MAC/frame stereo |
|---|---:|---:|---:|---:|
|128|784|16.333|7|9856|
|256|1040|21.667|5|7040|
|512|1552|32.333|4|5632|
|1024|2576|53.667|3|4224|

These are guard-only latency and arithmetic bounds, not measured CPU cost. Add the composite limiter latency and existing saturation latency for the eventual chain. This approach trades substantial extra cost and delay for a specified finite FIR-grid bound. Numerical headroom 1e-5 and optional margin match offline prototype. No runtime post-verifier in the streaming prototype; offline tests remeasure actual output. The current detector's extreme-edge limitation remains; no continuous reconstruction or codec/DAC guarantee. The code is a candidate for benchmarking, not approved for production.

## Verification
24 configurations, four block widths, mono/stereo, quiet/random/tone/impulse stimuli, irregular short and long finite records including component-slot wrap. Compare against already NumPy-audited offline prototype, exact delay/reset, gain/audio tolerances, verify actual rounded output finite grid, invalid config and nonfinite input. Optimized and ASan/UBSan tests plus separate 32x256-frame timing per configuration in the existing Linux audit. Benchmark measures guard only; reports mean and maximum block mean per-frame time, expressed as budget percentage for 48/192 kHz. Shared runner observations, no deadline or host certification. New CI pending. No plugin integration or presets.

## Next gate
Assess actual timing and attenuation; optimize or reject the streaming design if it is too costly. Explore lower-cost output protection and explicit bandwidth/estimator policy; maintain independent FFT diagnostics. Define host ordering, fixed latency, controls and bypass only after acceptable numerical/performance results. No changes to main.

## Audit #6 verified
[Run 46454915758](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46454915758) passed optimized and ASan/UBSan 385,689 checks each, max gain errors 5.5511151231257827e-17 and 1.1102230246251565e-16 respectively, exact float audio, maximum FIR excess -0.20008657886626563 dB. Object size 238,968 bytes on that runner. Baseline stereo mean budget at 48/192 kHz: B128 13.033/52.1322%, B256 8.7013/34.8052%, B512 6.48552/25.9421%, B1024 5.38566/21.5426%. Guard alone; 256-frame block means, shared Linux runner. New sparse FIR candidate and paired audit in STREAMING_GUARD_OPTIMIZATION.md.
