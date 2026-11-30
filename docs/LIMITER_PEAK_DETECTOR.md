# Phase 6.1 — experimental limiter peak detector

The existing TruePeakInterpolator (meter) remains unchanged, including 4x/2x/1x policy and historical EBU regressions. It is not safe to infer a limiter ceiling guarantee from that estimator. This increment introduces a standalone candidate for future limiter control, not a limiter or replacement meter. No change to active VST3, latency, parameters, state or version.

## Design
Cascaded polyphase interpolation: first 2x Kaiser-windowed sinc, half support 256 input samples, beta 3; second 4x on the doubled rate, half support 16 doubled-rate samples, beta 8. Each stage has unity DC phase gain and exact integer phase, mirrored inline double histories; no allocations, locks or transcendentals in process/reset. Always 8x at all base sample rates including 192 kHz. Frame returns eight ordered interpolated samples and their absolute maximum; phase zero equals input delayed by 264 samples (256+16/2). Delay is detector-only until integration. Flush 528 zero input samples for a finite file. 704 fractional-phase MAC/input/channel vs 3584 for direct 8x with half support 256; operation count, not measured runtime. Prepare is quiescent and constructs coefficients.

## Local preliminary numerical investigation
NumPy periodic convolution, 17 fractional offsets, period 960, analytical unit-peak coherent banks. Legacy 4x/half80/beta3 min -1.385 dB for bins 471..478; candidate approx -0.02835 dB on same bank. Across seven selected banks candidate approx -0.055 to +0.002 dB. The more extreme period-4096 bank bins 2040..2047 (0.49805..0.49976 Fs) still reaches approx -2.293 dB. This is a material limitation and not a solved arbitrary near-Nyquist problem. Finite support and finite phase grid both limit reconstruction; exact Nyquist ambiguity and signal bandwidth assumptions require care. No fixed compensation margin inferred from these stimuli alone.

## Verification
Standalone C++ tests: integer phase/sample lower bound, silence/invalid input/extreme finite floats, DC gain, tail and analytical banks. Independent Python zero-stuffing/direct convolution compares all eight phases over 2048 deterministic samples plus 528 flush samples, tolerance 2e-12, then reports old/new periodic sweep (extreme-edge case diagnostic). Focused Linux CI with ASan/UBSan. Pending actual C++ execution at commit creation; preliminary NumPy simulation was executed locally. Not integrated or benchmarked.

## Remaining gate
Investigate tighter conservative bounds or a defined supported bandwidth, evaluate alternative kernels and real-time cost, establish limiter lookahead and output remeasurement policy. Do not equate 8x grid maximum with continuous peak guarantee. Existing BS.1770-style meter and tests stay unchanged until a deliberate validated integration decision.

## CI budget
To reduce repeated Windows builds while working on isolated Phase 6 DSP, automatic push build excludes feature/phase-6; full Windows CI still runs on PR, main/other branches or manual dispatch. The existing saturation/FFT benchmark now triggers only when relevant files change or manually; new detector benchmark not yet implemented. Focused true-peak audit runs on relevant Phase 6 pushes, cancellation enabled. Revisit full build policy before integration. No billing settings changed.

## Audit #1 verified
[Run 46447903043](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46447903043) passed optimized and ASan/UBSan 9,378 checks each, zero failures; NumPy comparison 20,608 phase samples, maximum absolute error 2.4424906541753444e-15. C++ selected bank min/max -0.05512390105/+0.002284210653 dB; NumPy extreme edge -2.292518227314441 dB. This validates implementation and selected cases, not a universal bound. New scalar scheduler in LOOKAHEAD_GAIN.md; detector unchanged in 6.2a.
