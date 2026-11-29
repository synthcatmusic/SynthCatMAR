# Phase 5 DSP performance baseline

Baseline behavior: Build #40 passed at b993028; owner confirmed GUI and Auto Gain smoke use in FL Studio. This increment adds measurement infrastructure only, not DSP changes.

Run from repository root:

    cmake -S tools/benchmark -B perf-build -DCMAKE_BUILD_TYPE=Release
    cmake --build perf-build --config Release --parallel

Linux: ./perf-build/SynthCatDspBenchmark > benchmark.csv
Windows: perf-build/Release/SynthCatDspBenchmark.exe > benchmark.csv

The separate DSP performance workflow runs the production headers on Windows and Linux in Release, uploads CSV and environment metadata, and logs the highest average deadline utilization. Timing is observational, not a pass/fail threshold on shared virtual runners. Invalid numerical output or unexpected frame counts fail the job.

## Coverage
- 324 saturation cases: six rates, three oversampling factors, three block lengths (64/256/1024), six modes (four models with Auto Gain enabled, warm bypass, rapid model/parameter automation with Auto Gain). Stereo, deterministic two-tone input. 16 warm-up blocks, 64 timed blocks per case. Includes reference lookup and engine target updates, excludes filling input, verification, allocation, prepare and JUCE/chain overhead.
- 72 analysis cases: six rates, six FFT lengths and smoothing off/on. Four PRE/POST FFTs, stereo stats, scope trace and active snapshot copy. Full initial frame and two warm-up hops, 16 timed hops. Measures assembler on one thread, not queue contention, worker scheduling, GUI paint or concurrent saturation.
- Reference table one-time construction and inline object sizes (not full heap footprint).
- CSV: mean/p50/p95/max elapsed wall-clock microseconds, period budget, mean/max percentage of that budget and number of observations over budget. Saturation budget is block/rate; analysis budget is hop/rate. Percentages are isolated single-thread budget utilization, not FL Studio CPU readings; do not sum them as a whole-plugin CPU figure.

## Host protocol (manual)
On the same machine and project, select a stable audio device and buffer, record host, sample rate, buffer, CPU model and background load. Compare empty project, one plugin in bypass, each active factor, Auto Gain off/on, FFT 4096/32768 with smoothing off/on, editor hidden/open, then several instances. Record FL Studio CPU meter and underruns, audio drop counter and subjective responsiveness. Repeat for 44.1/48 kHz and any higher rate actually supported. No mandatory CPU target until measured. Do not equate runner results with owner hardware.

## Open gates
No benchmark results at commit creation; Windows/Linux workflow pending. Real DAW load, concurrent FFT/GUI/multi-instance profiling, allocation coverage, alias sweeps and final audit still required. Warm bypass still computes wet audio; consider optimization only if measured benefit and exact aligned bypass/transition behavior are preserved. No new release or merge.

## Baseline #1 (20a1d9a)
Both jobs completed successfully: Windows and Linux, 396 cases each. [Run 46316438777](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46316438777). Job logs report highest mean-budget rows: Windows x8 automation 192 kHz/256 samples 48.238125% mean, 67.86% max; Linux same configuration 60.41441602% mean (maximum truncated in log); Linux x8 automation 176.4 kHz/64 samples 71.66577735% mean (maximum truncated). Windows steady Tube x8 192 kHz/256 26.25140625% mean, 38.7225% max. Linux warm bypass x8 192 kHz/64 32.80469063% mean. Full CSV artifacts are available from the run, but not parsed for this increment. Shared runner results do not establish DAW CPU or reliable cross-run speedups.

## Polyphase ring optimization candidate
Split upsampling and decimation histories into base-rate phases and use mirrored 64-sample circular histories. Eliminate inserted zero storage and per-tap index masks. Three 128-double mirrored histories replace two 256-double histories per stage (25% less sample storage); same 129-tap FIR coefficients, centre phase, symmetric accumulation order, factor, latency and nonlinear processing. No other DSP changes. 12 legacy-stream comparisons of 8192 samples, reset, ring wraps and invalid/extreme inputs; existing reference and regression checks retained. No claim of speedup or successful tests until CI runs. Compare identical benchmark configurations on both platforms; runner variability remains a caveat.
