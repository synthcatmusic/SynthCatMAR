# Phase 7.3e4 — stereo partition phase staggering (local prototype)

Base: local 7.3e3 Q8 variant. No changes to the earlier engines, main, APVTS, host latency or production processor. No GitHub writes or Actions. This package contains the earlier prototypes and evidence plus the new wrapper, independent comparison suite and paired benchmark.

## Design

Two independent Q8 distributed engines share the same control targets and input sample clock. At prepare/reset, snap both ramp states as usual, then pre-roll only the right engine with P/2 silent samples. This shifts its internal partition boundaries by half a partition; it does not delay the incoming audio or change the algorithmic delay D+P = round(.020*Fs)+P. The pre-roll is identical to appending P/2 zeros before the beginning of a zero-state convolution, and does not advance any live ramp because reset snaps to latest target. Both channels receive subsequent targets at the same sample index. Overlap-add grouping differs, so rounding can differ from synchronous operation. No inter-channel spectral sharing, extra delay lines, parallel threads or live filter design. Prepare is quiescent; processing, reset and target setters are single-owner operations. Reset now includes P/2 silent iterations of the right engine (bounded but not zero cost; reset timing not benchmarked). Buffers must be valid and nonoverlapping.

## Validation

GCC 14.2.0, Linux x86_64, AMD EPYC 9V74. Strict C++17 -O2: 1,944,181 checks passed; same count ASan/UBSan, no diagnostics. Ordinary global new/new[] instrumentation: 1,944,200 checks passed, positive control, no tracked allocations in the tested processing, setters and reset regions (not comprehensive allocator coverage). Six rates 44.1/48/88.2/96/176.4/192 kHz x P128/256/512 = 18 configurations. Sample-by-sample comparison against two original Q8 engines, randomized stereo inputs, duplicated input for interchannel comparison, random block equivalence (exact within new engine), repeated and mid-ramp targets, invalid target and block calls, nonfinite inputs, signed zero fixture, reset and impulse reconstruction at the declared latency. Maximum absolute band error vs synchronous Q8: 3.33066907388e-16; maximum interchannel error for duplicated inputs: 4.4408920985e-16; maximum summed-band reconstruction error: 1.11022302463e-16. These are empirical bounded-input errors, not universal bounds or independent FIR validation. The earlier Q8 tests contain direct FIR reference comparisons.

## Performance

Paired ABBA, 27 combinations (44.1/96/192 kHz x P128/256/512 x host block 32/64/256); 5000 timed callbacks per architecture per case, 135000 per architecture. Same repeated input buffers and target schedule; warmup before measurement. Timing is percent of block deadline. Median per-case p99 reduction 18.00%, mean cost increase 0.48%; p99 improved in 22/27 cases. Median p99 reductions by buffer: 32 samples 34.40%, 64 samples 21.77%, 256 samples 8.05%. Deadline misses 35 -> 25 overall, 24 -> 13 at 32 samples, 8 -> 6 at 64, 3 -> 6 at 256. At 192k/P256/B32 p99 fell 51.2328% -> 33.6084% of budget; misses 11 -> 4. Counterexamples include 44.1k/P128/B64 (p99 2.469876 -> 4.156494%), 192k/P128/B32 (38.9268 -> 41.0424%). In a shared OS environment extreme outliers (including above 400%) cannot be attributed solely to DSP. Results are one measured round, not worst-case execution-time guarantees, not whole-plugin or DAW benchmarks. Keep as optional local candidate, not a production performance pass. Need repeat measurements, callback phase coverage, reset timing and full-chain CPU testing before selecting a default. When callback length spans both channel boundaries, staggering may not help.

## Reproduction

```sh
set -e
flags=(-std=c++17 -Wall -Wextra -Wpedantic -Werror -I.)
g++ "${flags[@]}" -O2 tools/reference/ThreeBandStaggeredStandalone.cpp -o /tmp/e4-opt
/tmp/e4-opt
g++ "${flags[@]}" -O2 -DSYNTHCAT_TRACK_NEW tools/reference/ThreeBandStaggeredStandalone.cpp -o /tmp/e4-alloc
/tmp/e4-alloc
g++ "${flags[@]}" -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie tools/reference/ThreeBandStaggeredStandalone.cpp -o /tmp/e4-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/e4-san
g++ "${flags[@]}" -O2 tools/reference/ThreeBandStaggeredBenchmark.cpp -o /tmp/e4-bench
/tmp/e4-bench > benchmark.csv
```

Next: characterize interpolated crossover frequency response and pre-ringing, validate callback phase dependence and choose a partition/latency policy; then consider production integration. Arbitrary live cutoffs, whole-plugin regression, official EBU rerun, Windows/DAW validation, listening tests and version release remain open.
