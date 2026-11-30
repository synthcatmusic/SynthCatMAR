# Phase 6.2a — lookahead gain scheduler

Standalone candidate. Not a complete limiter, not connected to the existing detector, host, meter or audio path. Version remains 0.5.0. No new parameters or reported latency.

## Mathematical contract

Let c[n] be an externally supplied maximum permissible scalar gain in [0,1]. L is lookahead in samples, W=L+1. Histories before sample zero are unity.

    m[n] = min(c[n-L], ..., c[n])
    g[n] = (m[n-L] + ... + m[n]) / W

The returned gain belongs to input sample n-L, marked valid only from n=L onward. Every contributing minimum contains c[n-L] in its window, hence g[n] <= c[n-L]. This proves a scalar constraint, not a reconstruction ceiling. In floating point the implementation explicitly clamps to the delayed cap as well. A sudden isolated cap reduction gives a linear W-sample gain-domain attack, followed by W-sample recovery (not final release behavior). No upward gain, no dB-domain smoothing. Nonfinite caps fail closed to zero. Zero lookahead is direct cap tracking.

## Implementation
Fixed inline minimum segment tree and rolling compensated sum of the minima. The active leaf count is the smallest power of two >= W. Maximum L=4096, at most 13 tree updates per input sample, independent of signal, no queue bursts, no allocation or transcendentals in process/reset. Fixed object storage about 160 KiB, independent of chosen L; revisit if many instances. prepare/reset require quiescence. Invalid prepare length rejected without changing state. Configuration is samples only; no host rate or milliseconds policy yet.

## Verification
Standalone C++ checks supported lengths 0/1/7/64/240/1024/4096, exact validity/cap constraints, reset, linear attack/recovery, invalid cap handling and one million sample stress. Independent NumPy sliding-window minimum and direct convolution compare 84,000 outputs (2e-12 absolute tolerance); zero cap violations required. Focused Linux CI with optimized and ASan/UBSan builds; new results pending. Existing detector audit reruns in same workflow; no new Windows builds triggered by this standalone increment.

## Reconstruction caveat and next gates
If an *ideal* bandlimited waveform f has angular bandwidth <= pi per base sample and finite global peak M, Bernstein's derivative inequality gives |f''| <= pi^2 M. A nearest grid point on an exact 8x grid is within 1/16 sample of a global extremum, where f'=0. Taylor's inequality then yields gridPeak >= M*(1-pi^2/512), or a conservative continuous peak margin of about 0.169 dB. This bound applies to the ideal waveform's exact grid, not the finite FIR estimate. It does not account for FIR error, and does not establish a universal detector margin. The existing extreme-edge bank still underestimates by 2.293 dB. Also, applying time-varying gain creates new spectral components: limiting each input peak or scalar cap is not proof of the reconstructed output ceiling. Future steps must design aligned detector/audio paths, release and stereo link, output verification and explicit reconstruction policy, including final output gain/order constraints. No True Peak guarantee claimed.

## Audit #2 verified
[Run 46449832594](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46449832594) passed optimized and ASan/UBSan scheduler checks (268,471 each, zero failures), including million-frame stress; 84,000 independent reference values, maximum absolute error 2.6645352591003757e-15, no cap violations. Detector tests reran successfully. New release/link stage in LIMITER_GAIN_ENVELOPE.md; aligned audio/detector integration remains pending.
