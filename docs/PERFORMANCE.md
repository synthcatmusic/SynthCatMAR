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

## Performance #2 (ad29637)
[Run 46317113671](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46317113671) succeeded on both platforms, 396 cases each. Displayed log rows (mean percentage of isolated block budget, x8 automation, 256 samples): Windows 96 kHz 24.05894531 -> 23.96853516; Windows 192 kHz 48.238125 -> 46.73601562 (max 67.86 -> 53.1825); Linux 192 kHz 60.41441602 -> 54.87083203. Linux 176.4 kHz/64 regressed 71.66577735 -> 83.76047798; Windows 176.4 kHz/256 regressed 43.74814746 -> 61.10509351 (max 49.81232813 -> 90.20517187). Separate shared runners make these indicative, not a controlled speedup. Full CSV not inspected; Build #42 full regression still running when recorded.

## Paired performance comparison
A separate workflow pins A to the initial benchmark commit 20a1d9a, builds B from the candidate on the same runner, and executes A1/B1/B2/A2 sequentially per OS. All four raw CSVs, stderr, environment, matched 396-case comparison and JSON summary are uploaded. Report median of the two per-run means, p95 and other metrics, worst observed maximum across runs, over-budget counts and checksum delta. Mean ratios below 1 indicate lower observed elapsed time. The FFT cases are unchanged and act as a rough noise/control comparison, not a correction factor. Two repeats do not establish statistical significance; no timing threshold or cross-platform speed claim. Full plugin CI remains the numerical-equivalence gate. No production DSP changes in this measurement increment. Paired workflow runs on relevant Phase 5 pushes or manual dispatch; revisit baseline policy for Phase 6. Pending first execution.

## Paired performance #1 (82c43f2)
[Run 46317728147](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46317728147) succeeded on both platforms, ABBA, 3168 case executions. Median of candidate/baseline case mean ratios: Windows saturation 0.9459211105751573 (309/324 faster, 15 slower), Linux saturation 0.8174594163488674 (317/324 faster, 7 slower). No over-budget saturation observations in either revision/platform in these runs. Analysis control ratios Windows 0.9914141176004417, Linux 0.99911878661752; one Windows candidate analysis observation exceeded its budget, all other analysis observations within budget. Windows 192 kHz/256/x8 automation mean budget 40.04449219 -> 38.413652345%; Linux same case 44.608441405 -> 44.68154121%, worst max 46.6725 -> 91.7316%. Keep the FIR layout subject to full regression. Results do not guarantee deadlines in a host, or improvement in every case. Full CSV not independently parsed; summaries retrieved from both job logs.
