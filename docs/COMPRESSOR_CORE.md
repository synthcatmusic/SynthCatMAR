# Phase 7.1a — standalone compressor gain core

Base: approved Phase 6 merge 9f70e1a90767a1304be8b1099a30b2809b8f18e8 (v0.6.0). This increment is a candidate on feature/phase-7 only. No plugin registration, host parameters, GUI, state change, latency change or version bump.

## Contract

A single feed-forward instantaneous absolute-sample detector lane, with a continuous quadratic soft knee and hard-knee option. Gain reduction is calculated in dB; a first-order smoother selects attack when the target is more negative and release otherwise. Its time constants represent 63.2% traversal of a constant gain-reduction step after one time constant, not an industry-wide attack measurement convention.

For detector level L, threshold T, ratio R and knee width W, let x = L-T and m = 1/R-1. Hard knee: gain = m*max(0,x). Soft knee: zero below -W/2; m*(x+W/2)^2/(2W) inside; m*x above W/2. Linear gain is 10^(gainDb/20). Ratio 1 targets unity; changing to it while compressed releases the existing envelope, not instant bypass.

Provisional internal ranges, not frozen host parameter IDs:
- threshold -80..0 dBFS; ratio 1..40; knee 0..24 dB;
- attack 0.01..1000 ms, release 1..5000 ms;
- sample rate 8..384 kHz; detector floor -240 dBFS, cap +120 dBFS.

Nonfinite detector values are treated as silence; nonfinite settings revert to defaults. Finite out-of-range settings clamp. Only the owning thread may configure/reset/process; configure retains envelope. No dynamic storage, explicit locks or I/O in core. No claim of measured hard-real-time performance or whole-plugin allocation safety. Audio sample sanitization, makeup, dry/wet, RMS detection, stereo linking, parameter smoothing and routing are outside this primitive.

## Evidence (local, 2026-11-30)

python3 tools/reference/compressor_check.py
CXXFLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer' python3 tools/reference/compressor_check.py

Both commands completed successfully: 270 configurations, 72,090 frames, 216,270 scalar comparisons, maximum absolute discrepancy 1.15e-13 in reported mixed dB/linear quantities. The Python reference constructs the output curve separately and uses the exponential closed-form recurrence. The probe also checks fresh-state silence/NaN/infinity. The two tested files' Git blob hashes were verified against the uploaded branch:
- CompressorCore.h: a47bbc0309d3d693818b114d5f00f2ad1f7b42f1
- compressor_check.py: 7867eb3cc35aff3455ee992f338794ef4aaaee45

Scope limitations: fixed -18 dB threshold in the numerical sweep, selected positive stimuli, short step windows, no randomized automation, stereo, host integration, allocation instrumentation or measured CPU. Sanitizers cover this isolated probe only. No Actions dispatch or Windows build claimed.

## Next gate

Expand threshold/edge/negative/extreme and long time-constant tests, monotonicity and continuity, randomized/block partition and automation tests. Then design stereo linked/unlinked lanes, detector modes, makeup and parallel mix, define fixed-latency warm bypass and thread ownership, add allocation/CPU tests and CI before host integration. Transient shaper and three-band dynamics are later Phase 7 increments.

Phase 6 candidate Build #52 passed routine CI at 2cc2fcf; merge approved by owner. Remaining host checks and official EBU corpus are still open debt, as recorded in merge message. No public release authorized.
