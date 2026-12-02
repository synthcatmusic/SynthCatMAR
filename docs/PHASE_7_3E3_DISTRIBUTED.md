# Phase 7.3e3 — distributed tail MAC scheduling (local prototype)

Base: local 7.3e2 shared FFT. The archive includes earlier prototype sources, evidence and patches; no production processor, APVTS or host changes. No GitHub writes or Actions in this increment.

## Design and invariants

For input partition k, the accumulated frequency-domain output for each anchor is sum_{p=0}^{M-1} X[k-p] H[p]. The p>=1 spectra already exist while X[k] is being collected. Traverse them in ascending partition and bin order over the next P input samples, in quanta of Q samples. Q divides P; there are exactly Q*2*(M-1) paired complex multiply-accumulates per quantum (two banks; N=2P). At the boundary, compute X[k], write it to the next history slot, add p=0 last, and perform the two inverse transforms and overlap-add. Reset clears the accumulated sums and resets traversal. The ring slot written at the boundary is not read by the older-partition traversal. Fixed latency round(0.020*Fs)+P, dry alignment, ramp semantics, input sanitization and warm endpoints retain the previous design. Quiescent prepare, single processing owner, nonoverlapping valid buffers. Q=1 and Q=8 tested; other admitted template arguments not validated here. The cyclic shift of accumulation order changes rounding; no bitwise-equivalence claim against 7.3e2. Single-sample and random-block invocation retain exact numerical equality within each variant.

## Validation

Debian Linux x86_64 AMD EPYC 9V74, GCC 14.2.0. Strict C++17 optimized and ASan/UBSan runs: 2,231,191 checks per tested Q, no reported sanitizer diagnostics. Allocation-instrumented suite: 2,231,210 checks per Q, zero monitored ordinary global new/new[] allocations in tested regions, positive control; not comprehensive malloc/aligned allocation coverage. Six rates (44.1/48/88.2/96/176.4/192 kHz), partitions 128/256/512; 18 configurations per Q, random blocks, ramp retargeting, invalid inputs, reset and fixed endpoints. Both variants: max absolute difference from shared FFT 5.55111512313e-16, max blend error 4.32986979604e-14, reconstruction error 1.11022302463e-16, independent direct FIR error 8.78463968235e-15 (direct convolution at 44.1k/P128 and 192k/P512). These are measured errors for bounded fixtures, not universal bounds.

## Performance

Separate paired ABBA stereo crossover benchmarks for Q1 and Q8, each with 27 combinations (44.1/96/192 kHz x P128/256/512 x callback 32/64/256); 5000 timed callbacks per architecture per combination, 135000 per architecture per round. Each round has its own 7.3e2 baseline, so compare ratios within rounds, not raw counts across rounds. Q1: median p99 reduction 13.73% overall, 35.81% at 32 samples, 19/27 improved; median mean cost increase 3.75%; deadline misses 82 -> 49. Q8: median p99 reduction 17.10% overall, 40.00% at 32 samples, 21/27 improved; median mean cost increase 3.32%; deadline misses 101 -> 63 (32-sample subset 77 -> 35). The candidate is promising, not an unconditional improvement: e.g. Q8 192k/P128/B64 misses increased 8 -> 20. Both rounds include OS scheduler interference and are neither deterministic WCET nor DAW or whole-plugin benchmarks. Q1 benchmark used equivalent non-templated Q1 implementation before templating; final Q1 source passed all functional suites again. Q8 benchmark used final source. Prefer Q8 for follow-up research, not production admission. Remaining forward FFT, p=0 MAC, two inverse FFTs and overlap-add still occur at partition boundary.

## Reproduction

From archive root (bash):

```sh
set -e
for q in 1 8; do
  defs=()
  if [ "$q" = 8 ]; then defs+=(-DSYNTHCAT_DISTRIBUTED_8); fi
  flags=(-std=c++17 -Wall -Wextra -Wpedantic -Werror -I.)
  g++ "${flags[@]}" "${defs[@]}" -O2 tools/reference/ThreeBandDistributedStandalone.cpp -o /tmp/e3-opt
  /tmp/e3-opt
  g++ "${flags[@]}" "${defs[@]}" -O2 -DSYNTHCAT_TRACK_NEW tools/reference/ThreeBandDistributedStandalone.cpp -o /tmp/e3-alloc
  /tmp/e3-alloc
  g++ "${flags[@]}" "${defs[@]}" -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie tools/reference/ThreeBandDistributedStandalone.cpp -o /tmp/e3-san
  ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/e3-san
  g++ "${flags[@]}" "${defs[@]}" -O2 tools/reference/ThreeBandDistributedBenchmark.cpp -o /tmp/e3-bench
  /tmp/e3-bench > "benchmark-$q.csv"
done
```

Next: isolate partition-boundary service times and compare against steady-state callbacks; evaluate stereo staggering with explicit dry/phase alignment or nonuniform partition schedules, and pre-ringing/response of interpolated anchor filters. No arbitrary live cutoff design, full-plugin build, EBU rerun, native Windows/DAW test, version bump, PR or main merge.
