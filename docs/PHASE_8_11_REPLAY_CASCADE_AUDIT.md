# FineQ — IIR replay cascade comparison (research)

Baseline f98d950. This experiment compares current production static local crossfade with a finite-history reconstruction. Two mono Bell bands at 48 kHz, 36 cases each for downstream-only edit and both bands edited. Frequencies 10/100/1000 Hz (upstream 1.1x, changed downstream 1.2x), Q 1/30, initial gains +/-12 dB, deterministic tone, tone+noise/mixed tone, and tone followed by silence. Old cascade and counterfactual target cascade run for two seconds from zero. Journal captures one second of actual old per-slot inputs. Replay seeds new sections with that history; oracle uses target cascade's two-second history. All paths use the same local per-slot smoothstep blend semantics thereafter. Verify modeled cold transition sample-exact against production BlockSlotEngine before and during the complete transition/tail, not just standalone kernels. Fast candidate removes 50 ms warm-up but retains 20 ms fade; compare it to its own equally timed warm-state oracle. Neither oracle is an infinite-history or psychoacoustic reference.

Actual local GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off -pthread: 8,196,265 checks passed. ASan/UBSan -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie with leak detection/halt-on-error: same checks passed, same numeric results. Locally reconstructed dependencies verified exact blobs: BlockReplayHandoff.h ec488969c24b918a3ddf1e8532811e4bd5096732; BlockStateReplay.h 083862a66ed601b6a3c1da65deec1f81372d5162; AsyncStateReplay.h 445b059dffb66b9667bd7e8bb3bd7174994d13be; StaticSlotEngine.h 3618d8b94a6e09319ad61ed5b6cc3bac54086186; StaticBiquad.h 122031bc10d5fe2eba613d491151f5f90a5a1b45; BlockLiveSlotEngine.h 193b0962b6547c211cb5cd5d35b9fdc1e43908c5. Test blob 653e50c9f1a02f9c471d6f27b732a3b82915bd62.

Peak absolute output error across the 8160 samples following request (50 ms + 20 ms + 100 ms tail); means across scenarios, not RMS or listening thresholds.

| Edit | Candidate | Mean peak | Worst peak |
| --- | --- | ---: | ---: |
| Downstream only | Cold, existing 50+20 ms | .00657681925 | .0852214073 |
| Downstream only | Replay, 50+20 ms | .000240379478 | .00587493139 |
| Downstream only | Replay, 20 ms | .000253258151 | .00619151894 |
| Both | Cold, existing 50+20 ms | .00559057753 | .0445373696 |
| Both | Replay, 50+20 ms | .00667026666 | .081627487 |
| Both | Replay, 20 ms | .0180494623 | .184081097 |

At identical warm/fade timing, isolated downstream replay improved 27/36 cases, worsened 0; simultaneous edits improved 20/36, worsened 10 (1e-12 comparison tolerance). Remaining cases tie within tolerance. The difference is expected: old upstream output is not the counterfactual target input of the downstream filter. The shorter fast candidate has its own reference and is not an end-to-end latency benchmark.

Decision: do not activate generic multi-band history replay. Retain the current production path; possible later opt-in for a stable unchanged prefix and a single changed static slot, subject to strict epoch/revision guards, full capture/catch-up CPU and memory accounting, active dynamic and spectral interactions, native and target DAW validation. Alternatively reconstruct the whole target cascade from main input (more expensive and requires new reference/transition semantics). This is a bounded numerical study only; not listening tests, sustained FPS, full 70-suite run or a production performance guarantee. Added headless suite 70; no DSP or PDC changes, no Actions requested, no main merge.
