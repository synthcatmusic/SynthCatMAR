# Phase 7.1g1 — targeted compressor performance follow-up

Base 62a21486ca2aa19fb571dc0ed77b542511ef3162. The last full-plugin benchmark showed timing tails in audio and graphics; it was not a controlled comparison with the earlier baseline. This increment isolates the compressor block core (including history) and changes only redundant computations: cache the exact makeup pow result outside active ramps, update cache on reset/prepare and each ramp step; reuse identical gain at full stereo link, and evaluate only the selected detector gain at mode endpoints. All six envelopes still advance every sample. No approximations, curve/latency/parameter/state changes or history sampling changes.

## Reproduce the paired test

From a Git checkout containing the baseline commit, prepare a separate namespace for the original headers (do not modify baseline files). The local run used the supplied 0b1f221 ZIP; the five relevant header blob hashes were verified equal to the remote 62a2148 versions. The scalar header is unchanged in the intervening GUI-only commit.

```sh
tmp=$(mktemp -d)
mkdir "$tmp/baseline"
for f in CompressorCore StereoCompressorCore CompressorMixCore CompressorBlockCore CompressorHistory; do
  git show 62a21486ca2aa19fb571dc0ed77b542511ef3162:Source/DSP/Dynamics/$f.h | sed 's/namespace synthcat::/namespace baseline::/g' > "$tmp/baseline/$f.h"
done
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. -I"$tmp" tools/reference/CompressorPerformancePair.cpp -o "$tmp/pair"
"$tmp/pair" --verify-only
"$tmp/pair" > paired.csv
```

Local GCC 14.2.0 Debian C++17 -O2 strict warnings: 14,422,634 exact checks passed, also in separate -O1 ASan/UBSan no-pie run. Eight rates 8–384 kHz, mono/stereo, randomized partitions and samples, signed zero/NaN, control changes, reset, bitwise float output, equal segment gain and history bin values. This is equivalence to the prior implementation, not a new independent mathematical oracle. Existing scalar 14,474,502, stereo 589,854, mix 476,000, automation 384,008, block 295,651 assertions passed; zero tracked allocations in the block probe. The new comparison test initially had an incompatible combined auto declaration (separate namespace types), corrected before execution.

## Paired timing

Single CPU affinity (logical CPU 2), same process, alternating A/B, B/A, B/A, A/B; 18 cases (48/96/192 kHz, 128/256 samples, three settings), four pairs each, 524288 measured stereo frames per revision per pair with 200 warmup blocks. Includes copies, control updates when applicable and history writing, no reader/editor, no real-time scheduling. All checksums equal. Median of per-case median candidate/baseline elapsed ratios: 0.8972355 overall; 16/18 cases faster. Scenario 0 fixed Peak/full link: 0.883117, 6/6 faster; scenario 1 fixed RMS/0.4 link: 0.8972355, 6/6 faster; scenario 2 intensive automation: 0.9953635, 4/6 faster (worst case median 1.0134185). Short observational runs on a shared machine, not statistical proof or a whole-plugin CPU reduction. Raw CSV retained locally.

The current container no longer has the previous JUCE build tree; the available source archive is 0b1f221, not the latest GUI. Full plugin build, strict EBU regression, native Windows, host timing and paired GUI/full-plugin performance remain pending for this change. No claim that previous deadline overruns are fixed. Next: benchmark actual updated editor and full processor on matched revisions, profile history snapshot/path generation and unrelated limiter/FFT work; optimize only measured hotspots. No Actions dispatch, no PR/merge/release; [skip ci] on feature/phase-7.
