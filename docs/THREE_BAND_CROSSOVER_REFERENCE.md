# Phase 7.3a — complementary linear-phase three-band FIR reference

Base cb8ca15f590b51663ff85340d3019f8901f6af8b. Design candidate, standalone reference only. No plugin registration, changes to production signal path, parameters, state, GUI, version, host latency or workflow. Previous Phase 7.2 functional validation remains applicable to its unchanged production source; no new whole-plugin regression in this increment. Native Windows/DAW, listening and previous timing-tail investigations remain open.

## Design

For fixed preparation parameters, let D=round(0.020*Fs), N=2D+1. Two real, symmetric, DC-normalized windowed-sinc lowpass kernels a,b with cutoffs f1,f2. For k=0..2D, ideal kernel = (2*f/Fs)*sinc((2*f/Fs)*(k-D)) with normalized sinc, multiplied by Blackman window 0.42-0.5*cos(pi*k/D)+0.08*cos(2*pi*k/D). Normalize by sum. Store only first D+1 coefficients; symmetric paired samples use one shared circular delay line per channel. All coefficients and storage prepared outside callback. Output double precision bands L=a*x, M=b*x-L, H=x[n-D]-b*x. Therefore L+M+H=x[n-D] in exact arithmetic. Each kernel is symmetric and shares the same group delay where phase is defined, allowing phase-coherent neutral reconstruction; individual response zeros or negative lobes can cause phase ambiguity/sign inversion. Equal gains cancel crossover ringing in ideal arithmetic; independent dynamic gains can break this cancellation and expose pre/post-ringing. No assertion that phase-linear is always musically preferable to minimum-phase IIR.

Provisional 20 ms reference delay (882/960/1764/1920/3528/3840 samples at 44.1/48/88.2/96/176.4/192 kHz), not an approved new host latency. Prototype accepts finite Fs in 44100..192000 Hz and fixed lower 150..800 Hz, upper 1500..8000 Hz, defaults 180/2500 Hz. Range choices are initial engineering choices, not validated parameter UI or exhaustive proof over all accepted continuous settings. Invalid prepare preserves previous valid configuration; prepare may allocate/throw and must run with processing quiescent. Unprepared process returns zero bands, nonfinite input sanitized to zero, reset clears ring. One processing owner per instance, no allocations in process by inspection (no allocation instrumentation yet), independent instances per channel. No live cutoff automation or mixed dry/bypass/solo path.

## Independent numerical tests

Debian GCC 14.2.0 C++17 -O2 strict warnings/Werror: 801740 checks passed, also 801740 with ASan/UBSan -O1 -g no-pie halt_on_error, no diagnostics. Six sample rates x three fixed cutoff pairs (150/1500, 180/2500, 800/8000 Hz), seeded random input, impulse, nonfinite inputs, rejection preserving configuration, zero/unprepared, reset and independent channel silence. Neutral double-precision reconstructed sample tolerance 4e-15 absolute on tested bounded random fixtures. Exact impulse symmetry observed. Python NumPy 2.3.5 / SciPy 1.17.0 independent firwin/fftconvolve: 491886 scalar band sample comparisons, worst absolute difference 7.21644966006e-16. Measured impulse responses evaluated on 131073 FFT frequency points including DC and Nyquist per configuration; largest complex sum deviation after removing expected delay 4.10921503588e-12; largest corrected imaginary component of any band 4.10924751777e-12 (numerical phase check, not phase-error in degrees at response zeros). Lowpass half-amplitude at exact cutoffs between -6.0216525 and -6.0198972 dB. Worst stopband amplitude across low/mid/high and tested configurations, at least 150 Hz outside appropriate band edges, -75.7203353 dB on finite grid. No universal analytic stopband guarantee, no blanket claim throughout transition bands. At 48 kHz default 180/2500: low/mid/high tested stopband maxima -83.0957/-75.7204/-83.0112 dB. Source blobs verified byte-for-byte against local tested files.

## Reproduction

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandCrossoverStandalone.cpp -o /tmp/crossover-ref
/tmp/crossover-ref
python3 tools/reference/three_band_crossover_check.py /tmp/crossover-ref --csv crossover-results.csv
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. tools/reference/ThreeBandCrossoverStandalone.cpp -o /tmp/crossover-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/crossover-san
```

## Next gate

Direct convolution is O(D) per input sample and unsuitable as an assumed production realtime implementation. Rough multiply count for stereo two kernels is 4*(D+1)*Fs per second (184.5 million at 48 kHz, 2.95 billion at 192 kHz), not a measured CPU benchmark. Next 7.3b: investigate partitioned FFT/overlap-save or hybrid FIR convolution, test alignment, fixed latency including scheduling, block partition invariance, numerical equivalence, allocation tracking and throughput; compare against an alternative phase-compensated IIR architecture if latency/cost/listening tradeoffs require it. Keep the final latency and crossover range subject to evidence before registering host parameters. Subsequently per-band compressors, smooth controls, reconstruction/dry-wet and latency-aware bypass, telemetry/GUI, presets, integrated performance and strict EBU/host regression. No Actions dispatch, PR, release or main merge. Single [skip ci] commit on feature/phase-7.
