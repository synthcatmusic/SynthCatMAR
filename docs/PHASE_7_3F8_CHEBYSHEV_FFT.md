# Phase 7.3f8 — local Chebyshev FFT feasibility gate

Base: supplied `SynthCat-Phase-7.3f7-time-varying-FIR.zip`. Existing files/engines unchanged. New standalone experimental header `ThreeBandChebyshevFFT.h`, tests, benchmark and independent NumPy study. Not registered in the production plugin. No remote writes or CI dispatch.

## Design

Partitioned overlap-save, FFT size 2P, P in {128,256,512}, stereo packed into one complex input (real L, imaginary R); real FIR coefficients preserve each channel. Both edges share the same history of input spectra. Each edge divides its cutoff range into equally sized cells no wider than 80 Hz (9 cells for 150–800, 82 for 1500–8000). Fit eight Chebyshev basis kernels per cell at roots of T8, using normalized Blackman-windowed sinc anchors and discrete cosine coefficients. These are precomputed and transformed outside processing in `prepare`. For each partition, record the exact per-sample 20 ms linear cutoff trajectory, then evaluate the static convolutions of each basis in every visited cell, summing with T_j(t) for the corresponding output samples. No interpolation between distant fixed cutoffs. The audio and its control trajectory are delayed one partition relative to the 7.3f7 direct reference: latency M+P where M=round(.020 Fs). This equals the original partitioned FIR delay, not the direct reference's delay M. Dry reconstruction uses the delayed raw input. Both channels use the same trajectory, no separate channel mode. The time-varying system is not LTI; static response precision does not establish absence of modulation artifacts or pre-ringing. Cell boundary approximation discontinuities are possible. No automation transport compensation policy for a DAW yet.

Prepare may allocate and must be quiescent; targets, process and reset require one owner. Targets must be finite and in supported ranges; repeated targets do not restart ramps; reset snaps latest target and clears histories. Invalid block calls leave state unchanged. Arrays provided by caller must be valid and nonoverlapping. Runtime work is bounded but worst-case expensive. No `fast-math`.

## Numerical feasibility

Independent NumPy study: four sample rates (44.1/48/96/192 kHz), four interval widths (40/80/160/320 Hz), six polynomial degrees (3/5/7/9/13/17), three interval positions in each of two cutoff ranges and 17 evaluation points per interval, 9,792 frozen response cases total (96 aggregate rows). Each case compares the polynomial kernel to a directly designed normalized sinc/window kernel; 8192-bin FFT (transform length 8192) and L1 kernel error. Sampled results, not universal bounds. For 80 Hz/degree 7 max L1 error 7.62735290333e-05 and max complex response error 5.51641158014e-05. 160 Hz requires substantially higher degree to reach comparable error; degree 13 gives 1.43585527030e-05 complex response error. 320 Hz degree 17 still gives 8.86170557548e-04. This illustrates the computational challenge of broad spans.

Optimized C++: 18 configurations (six rates, three partitions), 1,829,609 checks passed; 10,896 sampled band values compared against an independently evaluated exact direct convolution using the project's reference kernel design. Maximum exact error 2.60114778475e-06; maximum error vs 7.3f7 5 Hz-grid direct implementation after P-sample alignment 4.65349690918e-06; max neutral reconstruction error 2.22044604925e-16. Random block vs single-sample processing bit-identical within build, repeated targets, retargeting, nonfinite sample and invalid target/block, reset between passes. Seeded bounded input; not full validation of extreme finite input or all controls. ASan/UBSan and ordinary global new/new[] instrumentation restricted to two configurations (48 kHz/P256 and 192 kHz/P128) for this run, 223,927 / 223,930 checks respectively. No sanitizer diagnostics, zero tracked allocations in the tested region (positive allocation control); not all allocation APIs, not concurrent TSan validation. Direct reference may allocate only during prepare; exact oracle outside tracked region.

## Performance — reject this prototype for production

Local Linux GCC 14.2, -O3 -march=native, strict IEEE. Paired order direct/FFT then FFT/direct for each case. 3 rates, 2 partitions, 2 host block lengths (32/256), fixed and full-range retargeted sweeps = 24 cases, two repeats with 96 measured callbacks each per engine (16 warmup), 4,608 measured callbacks per engine. Percentages elapsed wall time / block duration. p99 uses nearest-rank and with 96 measurements equals maximum, so do not treat as stable tail quantile. Synthetic repeated random block input, unpaced local VM; timing includes scheduler and cache effects. Direct reference uses 10 Hz grid; FFT uses degree 7 at <=80 Hz, not exactly same precision or latency. Observed medians across both repeats, partitions and host block lengths:

| Fs | direct fixed mean | FFT fixed mean | direct sweep mean | FFT sweep mean |
|---|---:|---:|---:|---:|
| 48k | 3.27% | 3.42% | 5.53% | 34.22% |
| 96k | 13.42% | 10.79% | 23.43% | 65.12% |
| 192k | 55.06% | 36.74% | 94.43% | 133.46% |

Over-budget callbacks: direct 130, FFT 668, across both workloads. FFT basis storage at P256: 47,710,208 bytes at 48 kHz and 184,877,056 bytes at 192 kHz, versus 5,543,048 and 22,154,888 bytes for direct 10 Hz. Excludes buffers/temporary preparation. Reason: each visited cell requires eight convolutions, and fast sweeps cross many cells within one partition; large coefficient banks also incur memory/cache costs. Even fixed path currently evaluates eight bases per edge, instead of caching an exact static kernel. This implementation is an honest feasibility reference, not a recommended shipping engine. It does not show that all FFT-based approaches are impossible.

## Recommended next decision

Stop escalating experimental FIR automation as a prerequisite to the first integrated multiband. Use IIR for continuously adjustable cutoffs, with phase-compatible dry/wet and explicit neutral/bypass policy; keep exact dynamically generated FIR for discrete settings with controlled, documented transitions. In FIR mode consider commit-on-release / stepped automation only if host behavior is clear, and validate modulation and listening before promising fully continuous automation. Preserve constant reported PDC per mode or explicit stopped-playback mode changes; never silently change host latency while playing. Existing standalone IIR and FIR candidates must still be integrated/tested, including complete plugin performance, EBU and native Windows/DAW. The Chebyshev prototype remains an experimental reference. No new changes to GitHub/main, no Actions run, no release.

## Reproduction

```sh
OPENBLAS_NUM_THREADS=1 python tools/reference/three_band_chebyshev_study.py logs-f8
src=tools/reference/ThreeBandChebyshevFFTStandalone.cpp
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Wpedantic -Werror -I. "$src" -o /tmp/f8test && /tmp/f8test
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_TRACK_NEW -I. "$src" -o /tmp/f8alloc && /tmp/f8alloc quick
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. "$src" -o /tmp/f8san && ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/f8san quick
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandChebyshevFFTBenchmark.cpp -o /tmp/f8bench && /tmp/f8bench
```
