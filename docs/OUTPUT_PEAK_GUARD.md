# Phase 6.4a — output reconstruction guard research

Audit #4 established exact audio agreement in 115,784 frames, but reconstructed output overshoot reaches +0.812596 dB on the finite cascade FIR grid and +0.782310 dB on the guarded periodic FFT32x grid. At 5 ms, maxima are +0.008017/+0.096627 dB respectively. At L=4096, FIR excess is negative but periodic FFT excess reaches +0.029457 dB. The input-controlled limiter is insufficient for output ceiling claims.

## Prototype: overlapping contribution budgets
For a finite record x and power-of-two block width B, define triangular weights w_b[n]=max(0,1-|n-bB|/B). Their sum is one for every input sample. Let R denote the fixed cascade interpolation operator of Phase 6.1 (linear, finite support, eight phases per input). Set z_b=R(w_b*x) and A_ch[k]=sum_b |z_b,ch[k]|. For each b choose common stereo scalar g_b<=1 and <=T/A_ch[k] for every channel and grid point in the full finite support of z_b. Then |R(y)_ch[k]|=|sum_b g_b*z_b,ch[k]|<=sum_b g_b*|z_b,ch[k]|<=T, where y=sum_b g_b*w_b*x. This is an exact-arithmetic bound for the specified finite FIR grid, not the ideal bandlimited waveform. No cancellation is assumed. The common gain linearly interpolates between adjacent block centers and cannot amplify. No block-edge gain steps; slope changes and possibly substantial over-attenuation remain.

Research target T=ceiling*10^(-marginDb/20), with optional 0..3 dB margin (0.2 dB in audit; empirical setting only). Separate 1e-5 numerical headroom; final actual float output is checked against T by the existing detector, with zero flush. If excess or invalid input/config, reject rather than return unverified result. This finite-grid verification is not a continuous-peak certificate. The extreme near-Nyquist estimator error persists; no universal headroom inferred. Future alternative may use less conservative local optimization or an explicitly bandlimited output architecture.

## Scope and cost
Offline C++ research prototype, not realtime: dynamically allocates entire bounded finite record (up to 131072 frames), budgets and results. B=128/256/512/1024. Mono/stereo, common gain even when earlier limiter is independently linked. No changes to LimiterEngine or active plugin. No runtime latency chosen; a streaming realization would require finite future support analysis, bounded buffers, sufficient additional delay, performance proof and integration. Do NOT call from the audio thread. No presets. The prototype is a benchmark for correctness/quality tradeoffs, not a decision to ship it.

## Tests
12 C++/NumPy configurations (four 4096-frame stimuli including actual zero-lookahead engine output, three block widths). Direct convolution reference using full-record masks, comparison of 49,152 frames, two channels, gains; finite FIR target gate, quiet exact identity, common gain and boundedness, short/empty mono, bad configurations and ASan/UBSan. Explicitly report FFT32x output excess, RMS change and minimum gain for each case; the FFT measurement is diagnostic, not a universal bound. New CI pending.

## Next decision
Measure over-attenuation and runtime before selecting production architecture. Need a standalone streaming prototype with latency/cost evaluation or a less conservative reconstruction-constrained solver. A defensible True Peak claim requires specified estimator/bandwidth scope, independent output tests, and ordering constraints (no positive post-limiter gain). Existing meter, VST3 and main unchanged.

## Audit #5 verified
[Run 46453289105](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46453289105) passed optimized and ASan/UBSan 162,236 checks each, zero failures; 49,152 frames, max gain error 1.5543122344752192e-15 and exact float audio reference. Max FIR excess -0.20008668866024593 dB, max FFT32x excess -0.12618577781920765 dB, worst RMS change -1.2786526731391241 dB. Selected records only. Streaming equivalent candidate in STREAMING_OUTPUT_PEAK_GUARD.md.
