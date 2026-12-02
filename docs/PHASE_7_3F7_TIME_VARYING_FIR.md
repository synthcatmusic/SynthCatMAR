# Phase 7.3f7 — piecewise cubic time-varying FIR reference

Base: supplied 7.3f6 archive. Existing engines untouched. New `ThreeBandTimeVaryingFIR.h` implements a direct symmetric stereo convolution with one shared cutoff ramp per edge and four-neighbor Lagrange interpolation of individually normalized Blackman-windowed sinc kernels. The bank includes ghost anchors one spacing outside each permitted range. It supports 5/10 Hz grids and continuous cutoff values in 150–800 / 1500–8000 Hz. Each sample evaluates the interpolated coefficient for its current output-time cutoff, rather than fading distant static outputs or waiting for intermediate bank preparation. A full-range step settles after round(.020 Fs) samples if not retargeted; repeated identical targets do not restart ramps. Retarget from current position. Reset clears history and snaps to latest target. The ramp is linear in Hz, not log Hz. Single processing owner; prepare is quiescent and allocates; no concurrent target writes or reset promised. Mono can duplicate input; no host wrapper yet.

Each band's instantaneous kernel is symmetric; the time-varying system is not LTI and cannot be described by a single phase or frequency response during a sweep. With x delayed by M=round(.020 Fs), low=a*x, mid=b*x-a*x, high=x[n-M]-b*x. Therefore neutral reconstruction is algebraically complementary. Direct prototype has delay M (20 ms nominal), not M+partition as in the FFT engine. This is not a reduction in the integrated plugin's reported latency; no PDC changes. The intrinsic linear-phase FIR pre-ringing with nonuniform band gains remains, and modulation artifacts during fast changes need listening/signal tests.

Four anchors (t in [0,1]) have weights -t(t-1)(t-2)/6, (t+1)(t-1)(t-2)/2, -(t+1)t(t-2)/2, (t+1)t(t-1)/6. At anchor endpoints use exact precomputed kernel. Mirrored double history provides a contiguous window. Four independent sums per channel allow compiler vectorization without fast-math; `SYNTHCAT_TVFIR_SCALAR` reproduces the scalar reference (different FP summation order). Precomputed banks alone at 48 kHz: 5,543,048 bytes (10 Hz) or 11,039,968 (5 Hz); at 192 kHz: 22,154,888 or 44,125,408. Excludes ring/object/temporary prepare memory.

## Correctness

Both scalar and four-lane optimized C++17 passed 1,334,155 checks in 12 configurations (six rates and two spacings); ASan/UBSan passed same count. Four-lane maximum sample error 1.7141554747e-05 against 8,208 direct exact band-sample comparisons using fixed reference filter design and a separate direct history convolution. Maximum neutral reconstruction error 1.11022302463e-16, ramp error 1.06047082227e-09 Hz. Random host block vs single-sample processing exact within same build; invalid calls, reset, nonfinite sample and target, retarget, repeated target, full sweep and exact final anchor tested. Allocation instrumentation passed 1,334,168 checks including positive allocation control, zero ordinary global new/new[] calls in tracked processing/target/reset regions (oracle excluded; no exhaustive malloc or aligned allocation coverage). Initial GCC O3 instrumentation warning about replacement operator new/delete resolved by noinline replacement new, not suppression. No thread sanitizer claim, prototype is single owner.

Separate C++ probe and independent SciPy `firwin` per-output convolution: 15,336 band samples compared (7,668 per spacing). 5 Hz worst 1.46408609242e-06; 10 Hz worst 2.38138291227e-05. Frozen response grid 1,080 cases total (six rates, two edges, nine cells, five fractions, two spacings), 32,768-point FFT; maximum absolute complex-response error 2.14737295994e-05 (5 Hz) / 3.32347024775e-04 (10 Hz). Sampled fixtures and grids, not universal bounds or listening validation. This is not an exact arbitrary-frequency FIR; interpolated anchors approximate exact cutoff filters, exact at anchor points. Mid-band error can combine the two edge errors.

## Performance — reject direct approach as production engine for full supported range

Native GCC -O3 -march=native, strict IEEE (no fast-math), local AMD EPYC VM. Four rates (44.1/48/96/192 kHz), 5/10 Hz, 32/64/256 sample callbacks, fixed anchor or repeatedly retargeted full-range sweeps. 160 measured callbacks per case following 20 warmup callbacks, 48 cases and 7,680 measured callbacks per architecture. Synthetic repeated random block input, not a paced audio host. Scalar and four-lane sequential runs, not paired ABBA or statistical real-time guarantee. Percentages normalize elapsed wall time to block/fs. Sweep median mean utilization / median p99 by sample rate (over 6 configurations each):

| fs | scalar mean | four-lane mean | scalar p99 | four-lane p99 |
|---|---:|---:|---:|---:|
| 44.1k | 7.91% | 4.88% | 16.24% | 9.12% |
| 48k | 9.29% | 5.91% | 19.56% | 14.02% |
| 96k | 38.20% | 24.58% | 61.81% | 35.52% |
| 192k | 151.51% | 95.47% | 237.52% | 119.58% |

Across all fixed and moving cases, callbacks over budget scalar 1,920 / four-lane 251 (243 of four-lane misses were 192k sweeps). Scheduler effects included. Direct 4-lane sweep at 192k is not viable as a default production engine, even before dynamics, meters and GUI. Memory and cost increase substantially with sample rate. Do not select architecture solely from this single microbenchmark. Fixed direct path also too costly at high rates relative to FFT. Both variants retained for reference and reproducibility. No full plugin, Windows, EBU, listening or Actions validation. GitHub unchanged.

## Next

Explore partitioned spectral-basis evaluation: precompute FFTs of anchor kernels offline, use shared input spectra, evaluate the four static convolutions needed for each local cell, then combine outputs with per-sample cubic weights. Crucial: a full high-edge 6500 Hz / 20 ms sweep crosses 650 cells at 10 Hz (roughly one per 5.9 samples at 192 kHz, and roughly one per 1.5 samples at 48 kHz), so naive FFT per visited cell is impractical. Investigate larger local polynomial spans using higher-order Chebyshev bases, or multirate/control-rate interpolation, with quantitative error and CPU gates; do not assume speedup. IIR continuous automation remains the viable fallback; FIR dynamic bank for discrete changes. Resolve phase-compatible dry/wet, fixed PDC/bypass mode policy and integration before release.

## Reproduction

```sh
src=tools/reference/ThreeBandTimeVaryingFIRStandalone.cpp
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -I. "$src" -o /tmp/f7 && /tmp/f7
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_TVFIR_SCALAR -I. "$src" -o /tmp/f7scalar && /tmp/f7scalar
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_TRACK_NEW -I. "$src" -o /tmp/f7alloc && /tmp/f7alloc
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. "$src" -o /tmp/f7san && ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/f7san
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandTimeVaryingFIRBenchmark.cpp -o /tmp/f7bench && /tmp/f7bench
# add -DSYNTHCAT_TVFIR_SCALAR for baseline benchmark
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandTimeVaryingFIRProbe.cpp -o /tmp/f7probe && /tmp/f7probe > /tmp/f7probe.csv
OPENBLAS_NUM_THREADS=1 python tools/reference/three_band_time_varying_check.py /tmp/f7probe.csv logs-f7
```
