# Phase 7.1g3 — limiter lookahead optimization and FFT investigation

Base 7c8bceafe1ad251837fcce15736358893f92e583. Retain only the conservative unity-leaf fast path in LookaheadGainScheduler: if incoming sanitized cap and stored leaf are both exactly 1, all ancestors already reflect that leaf, so omit the redundant tree write and walk. All ring advancement, minima history, compensated sum, cap clamp, validity, reset and lane alignment remain unchanged. Other caps (including signed zero) take the original update path. No new allocations, approximation, latency, parameters, state or output-guard changes. FFT production source remains unchanged.

## Paired investigation

Local source archive predates the current GUI; compared relevant limiter/FFT baseline file hashes to current remote (LookaheadGainScheduler 35363f878c3bab9d8546537f3f565e62546ba618; AnalysisCore f5686df431035e325005adf71f238981066263b2). GCC 14.2 C++17 -O2 strict warnings. Same process, ABBA order, four pairs per case, 262144 caps per lookahead bank run, six warm lanes, 48/96/192 kHz, unity, intermittent random caps every 17 samples, or dense random caps plus lookahead modulation. Final per-case median candidate/baseline times:
- Unity: .2857/.2323/.2453.
- Intermittent: .3960/.3709/.3511.
- Dense + automation: .9009/.9324/.9095.
Median of nine per-case medians .3708935; nine of nine faster in this run. Isolated single-channel scheduler bank including loop overhead, not whole limiter or callback deadline. Earlier branch-per-ancestor early exit had up to 36% dense-case regression; broader unchanged-positive-leaf fast path had up to 12% regression; both discarded. FFT fused permutation/window candidate median .9528445 but max size slower; precomputed swaps candidate median .99230675, 8192 regression ~18%; both discarded. Final FFT unchanged control median .98913975 demonstrates timing noise. Short shared-environment measurements, no guaranteed improvement on every machine. No claim previous GUI/whole-plugin deadline misses resolved.

Reproduce from checkout containing the baseline commit:
```sh
tmp=$(mktemp -d)
mkdir "$tmp/baseline"
for f in Source/DSP/Limiter/LookaheadGainScheduler.h Source/DSP/Limiter/VariableLookaheadScheduler.h Source/DSP/Analysis/AnalysisCore.h; do
  git show 7c8bceafe1ad251837fcce15736358893f92e583:$f | sed 's/namespace synthcat::/namespace baseline::/g' > "$tmp/baseline/$(basename "$f")"
done
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. -I"$tmp" tools/reference/LimiterFftPerformancePair.cpp -o "$tmp/pair"
"$tmp/pair" --verify-only
"$tmp/pair" > paired.csv
```

## Validation

1,116,318 combined exact checks per normal and ASan/UBSan (-O1 -g -no-pie) run: 600,000 scheduler frame comparisons across six supported rates, randomized sparse caps/lookahead, reset, negative zero and NaN; FFT bins for six sizes and four windows, random/zero/DC/nonfinite inputs. FFT comparison in final build is an unchanged control. All passed, no sanitizer diagnostics. Final timing checksum comparisons exact. Additional standalone tests from local archive: LimiterEngineStandalone 1,263,125 checks; GuardedLimiterEngineStandalone 3,257,168; LimiterGainEnvelopeStandalone 1,463,706; CombinedLimiterAuditStandalone 3,148,512; zero failures. Combined audit 36 configurations, 294948 frames; finite FIR grid ratio .999990011534902 (not ideal reconstruction guarantee). The new test and scheduler blobs match local compiled source. No full current JUCE build, strict EBU run, native Windows, host, GUI or whole-plugin performance in this increment; previous build cache is absent. Next reconstruct exact latest revision, run full strict regression and paired full-plugin benchmarks, investigate GUI rasterization and scheduling tails. Single [skip ci] commit on feature/phase-7, no main merge, PR, release or workflow dispatch.
