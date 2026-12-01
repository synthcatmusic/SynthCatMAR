# Phase 7.2f1 — transient shaper history cost and synthetic preset audit

Base cf20d78ea8d481b77307b08dd1277af0bdb7515d. Offline standalone audit, not a full-plugin timing or native host run. Current full build tree was not retained across sessions; only earlier g4 cache/build inputs and prior suite logs remained. Reconstructed exact current scalar core (3163147c002939bc9823cb1f31c6d28619404a7e), block core (7d0a3e6bb898754d8e5e44c2f020605ba6f4263a), history (40839834b5c3320195dd6a66a42bad4646904cdc), presets (37852471114e146749a2c59cc129617ccce0959e). Compared to pre-history block core 8090723605843b44d118b73578edb5335139086f (7.2c), unchanged scalar core. Local hashes matched remote before namespace substitution. No production code change; previous strict Linux result 146 tests, 24753 checks, zero failures or skips, EBU 118 comparisons belongs to 7.2e and was not rerun here.

## Paired standalone audit

New tools/reference/TransientShaperAudit.cpp blob b076f5a829906d698d8184d2bcce38b3d93be58e. GCC 14.2.0 Debian C++17 -O2 strict warnings, shared environment CPU quota four cores, pinned logical CPU 2. Original deterministic eight-second stereo fixture with synthetic kick, snare-like noise bursts, bass and sustained sinusoidal components, last half-second silence. 48/96/192 kHz, 128/512 samples, all six factory presets, four alternating AB/BA pairs per case. 36 cases, 144 pairs, 129024000 stereo frames per variant, 630000 timed blocks per variant. Each paired output bitwise identical including signed zero; Neutral identical to input. All outputs finite. Timed region includes process only, not copies, metric calculation or setup; no GUI, reader contention, chain bypass, automation, telemetry mailbox, host scheduling or other modules. Runs offline as fast as possible; individual block service times compared with nominal block duration. No hard realtime guarantee.

Median across 36 cases of median paired candidate/baseline mean ns/frame ratios 1.2421428155 (range 1.11462944..1.578839495). History writer raises isolated adapter cost; absolute times remain small. For Drum Definition stereo 128 frames, median candidate mean ns/frame 42.3056 / 43.7510 / 42.2638 at 48/96/192 kHz, i.e. 0.2031 / 0.4200 / 0.8115 percent of nominal audio period. Largest individual run mean fraction 0.87833 percent. Candidate p95 block time medians 5.033/5.0315/5.0245 us in these cases. Full 630000-block counts of service times exceeding nominal period: baseline 7, candidate 10; max candidate block 3662.14 us. Shared environment outliers and no scheduled callback model; do not infer dropouts. An initial five-preset run had median ratio 1.244807 and 107520000 exact stereo frames, then expanded to all six presets.

At 48 kHz, 128 frames, relative to Neutral (dB, sample peak / RMS in first 40 ms of each 500 ms beat / RMS from 120 to 230 ms of each beat): Mastering Punch +2.018/+1.449/+0.582; Soft Attack -2.692/-2.612/-1.594; Drum Definition +4.114/+2.836/+0.518; Sustain Lift +0.149/+0.317/+1.326; Tight Tails -0.163/-0.597/-2.568. These windows are defined by the fixture clock and contain other mixed components, not isolated physical attack/release measurement or listening assessment. Drum Definition peaks at -2.771 dBFS on this signal only. Gain is not loudness matched and boost can increase peaks above unity with other material.

## Rejected optimization

Experimental neutral fast path moved attack.next()/sustain.next() ahead of ratio math, retained all three envelope updates, returned dry if both ramp amounts and appliedDb exactly zero, otherwise same target equation. Compared against current history-enabled core; all six presets, 144 pairs, 129024000 exact stereo frames, same setup. Median per-case paired ratio for six neutral cases .84763146 (15.24 percent faster), but 30 active cases median 1.05291372 (5.29 percent slower), worst active median 1.22158179; all-case median 1.04380. Service overrun counts 9 versus 13. Rejected; restored original scalar core hash 3163147c002939bc9823cb1f31c6d28619404a7e. No claim of an optimization applied. Static preset tests are not sufficient for changing automation behavior.

## Reproduction

From a checkout containing 7.2c:
```sh
tmp=$(mktemp -d)
mkdir "$tmp/baseline"
for f in TransientShaperCore.h TransientShaperBlockCore.h; do
  git show d5c21aba0722217eee5637a6dff7fd8cdb7fa85f:Source/DSP/Dynamics/$f | sed 's/namespace synthcat::/namespace baseline::/g' > "$tmp/baseline/$f"
done
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. -I"$tmp" tools/reference/TransientShaperAudit.cpp -o "$tmp/audit"
"$tmp/audit" > history-cost.csv
```

Next 7.2f2: obtain current complete source/build tree, rebuild and verify strict EBU/GUI suite, extend integrated benchmark with transient closed/bypassed/active, meter/history, multiple instances and >5.12 s warmup, compare refresh/raster/audio deadline tails; real musical listening and Windows/DAW validation pending. Existing PluginBenchmark.cpp does not directly cover transient editor or enabled transient DSP. Phase 7.2 not closed. No version, production source, workflow, PR, release or main merge change. Single [skip ci] commit.
