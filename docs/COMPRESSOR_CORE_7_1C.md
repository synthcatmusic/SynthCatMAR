# Phase 7.1c — Peak/RMS stereo gain core

Base 4da9f50; Build #58 independently verified success for routine Windows jobs, compressor tests and EBU preparer; official corpus skipped. Owner requested conserving Actions minutes until next day; this increment uses a single [skip ci] commit on feature/phase-7, no remote dispatch, no PR or main changes. The test job is prepared for the next ordinary CI run.

## Model
Peak uses absolute instantaneous sample magnitude. RMS uses a per-channel one-pole mean-square estimator P[n]=P[n-1]+alpha*(x[n]^2-P[n-1]), alpha=1-exp(-1000/(Fs*tau_ms)), and sqrt(P). Tau is a power time constant, not a rectangular window; default 30 ms, provisional 1..500 ms. Power below 1e-24 is flushed. Finite magnitudes cap at 1e6, nonfinite input is treated as detector silence. Invalid mode falls back to Peak; invalid link defaults to full.

Six scalar envelopes stay warm: independent L/R and max(L,R) for each of Peak and RMS. At link=0 each channel uses its independent gain, at 1 both use exactly the common gain; in between the independent and common reductions are blended linearly in dB. Full link preserves relative channel levels when gains are later applied. No audio sample output, makeup, mix, lookahead or routing yet. Mode and link selection can jump in gain on abrupt changes; smooth transitions and optimization are prerequisites for host integration. Reconfigure/reset/process are single-owner operations. No measured realtime cost or allocation claim; six lanes are a deliberate provisional design.

## Validation
Local GCC C++17 -O2 strict warnings and separate ASan/UBSan -O1: 589854 assertions passed in each run, no reported diagnostics. Six sample rates 8..384 kHz, closed-form RMS step, independent alternative recurrence (hard knee, -20 dBFS, 4:1, 10/100 ms, 30 ms RMS), randomized asymmetric stereo, channel symmetry, mode switching, 0/0.37/1 and changing link, full-link equality, gain bounds, NaN and reset/infinite input. No claim for all settings, arbitrary automation or whole-plugin sanitizers. Local Git blob hashes: scalar core a47bbc0309d3d693818b114d5f00f2ad1f7b42f1; stereo core 20cc15ec0d0793cc7a9d59e757c1c864cb90ca8e; stereo tests 640273d66cfb1ceeff3ec4526b6c17be774de32a. CI pending on this increment.

Next: makeup gain and parallel mix, explicit finite-audio policy, smoothing, allocation and CPU tests before host integration. Version remains 0.6.0.
