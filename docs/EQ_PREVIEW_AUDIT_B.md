# EQ preview — Audit B: real-time performance and robustness

Base: exact Audit A source ZIP, 522 files; the benchmark baseline was verified byte-for-byte against every file in that ZIP. Local changes only. No Actions, GitHub changes, release or version bump. This is a focused audit, not a full native plugin acceptance.

## Findings and changes

1. `AutomaticEQHostController`: valid edits to unused global FIR settings (outside Linear Phase), spectral settings when the spectral stage is disabled, or fields of disabled spectral regions were causing needless requests to the DSP. For fixed banks this can initiate FIR reconstruction, warm-up and an audible-path crossfade even though the audio should not change. Compare the effective request with the last successfully accepted raw snapshot after complete host decoding and latency-policy checks. No-op edits remain accepted (accepted revision advances), but do not submit a DSP bank; preserve the raw values for later activation. A rejected request cannot replace the last accepted snapshot. Edits to conventional EQ bands remain conservatively classified as before, including disabled bands. No APVTS IDs/defaults/ranges changed. A subsequent active configuration still goes through the full DSP preparation/validation; dormant values are validated by the existing host decoder.
2. `FixedLatencyEQBridge`, `StagedSpectralEngine` and `InteractiveHybridEQBridge`: do not request external/PRE history if the conventional topology contains no active dynamic detectors or the prepared spectral engine uses neither auxiliary source. For fixed conventional and spectral stages requiring history at the same prefix, reuse the same KeyPair. Reader contract: deterministic, read-only aligned history, not a callback with required side effects. Keep both keys for all active conventional dynamic detectors, including internal source, because live source switching depends on warm filters. No changes to latency or filter algorithms. The chain's own history capture remains unchanged.

## Executed tests — GCC 14.2, C++17

- New optimized suite `audit_b_test.cpp`: 995,487 checks, no failures. Twelve dormant-edit scenarios (44.1/96 kHz, stereo, three phase modes, spectral on/off); exact audio equality against untouched controller while editing inactive controls, reject invalid inactive values, activate previously edited region, compare with direct activation and subsequent active spectral edit. Fifteen valid phase/dynamics/spectral cases for required key call counts and offsets.
- Same new suite ASan+UBSan: 995,487 checks, no reported diagnostics.
- Existing optimized `automatic_host_controls_test.cpp`: 265,624 checks, including 1,000 concurrent updates, 3,985 callbacks; no failures. Scheduling-dependent count. This is not a new TSan run.
- Existing optimized fixed-latency bridge test, `--reduced` (from Phase 8.10d cumulative archive): 530,073 checks, max normalized float output error 6.60386e-09, no failures. Seven representative configurations, not the full suite.
- Existing optimized programme-allocation test: 204,800 stereo frames, ordinary new/new[] and delete/delete[] both zero. Not a complete allocation or malloc/lock audit.
- Total optimized checks: 1,791,184 (excluding sanitizer repetition). Counts include individual samples, not independent test cases.

## Controlled benchmark

`audit_b_benchmark.cpp`, identical source for Audit A and B builds, `-O3 -ffp-contract=off -pthread`. 96 kHz, 64 samples, stereo, eight active Bell filters, Linear Phase Medium, 12,000 sample budget, spectral stage off; edit disabled region max cut every 60 callbacks (40 ms of simulated audio). Three trials, 1,200 callbacks and 20 edits per trial per version. Control calls serialized between audio callbacks (not a simultaneous thread workload); time for control excluded from audio callback measurements. Median of three trial statistics:

| Metric | A | B |
|---|---:|---:|
| Callback p99 | 96.513 us | 42.813 us |
| Control edit p50 | 4959.858 us | 4.798 us |
| Control edit p99 | 5708.644 us | 5.237 us |
| Final requested bank revision | 21 | 1 |
| Late callbacks (>666.67 us) | 0/3600 | 0/3600 |

Same printed output sum-of-squares checksum 1484.26279572 in all six runs (not proof of bit identity; exact sample equality separately tested). Approximately 55.6% lower callback p99 in this specific workload and 1034x lower median control-edit cost; the latter includes avoided design/allocation, not UI gesture-to-audio latency. No claims of universal performance improvement, hard real-time guarantee, concurrent host scheduling, GUI FPS or full SMT CPU. Raw per-trial results are in `SMT_EQ_Preview_Audit_B_benchmark.csv`.

## Reproduction

From integrated source, `g++ -std=c++17 -O3 -ffp-contract=off -pthread -I. -ISource tools/reference/eq/audit_b_test.cpp -o audit_b_test && ./audit_b_test`. For the benchmark substitute `audit_b_benchmark.cpp`. Use same benchmark file with `-I/path/to/auditA -I/path/to/auditA/Source` instead of B include paths. Sanitizers: `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`. Run full fixed, automatic, hybrid and native suites before release.

## Remaining gates

Full Linux/Windows VST3 build and native APVTS/persistence/GUI tests remain unexecuted; missing Linux development headers from prior build attempt, not reattempted in B. New TSan, full fixed bridge regression, interactive hybrid regression, full chain CPU and cross-thread contention benchmark, latency-incompatible presets, DAW PDC, audible transitions and acceptance remain. No new sample-accurate automation. Keep main unchanged; consolidate only on feature/phase-8 after local/owner validation. No binary included.
