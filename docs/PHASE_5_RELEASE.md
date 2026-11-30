# v0.5.0 — Phase 5 integration record

Candidate prepared on feature/phase-5; [PR #3](https://github.com/synthcatmusic/SynthCatMasteringToolkit/pull/3). Main remains v0.4.0 at 40af0fe726c6991b4d355efa39ea0899d82fa32a. No tag/public release or merge. Versioned candidate CI pending.

## Evidence before version bump

- [Build #44](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46318170890) (2c1a6c5), [#45](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46318558954), and [#46](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46318915696) (838dc0f) all passed routine jobs. #46 log: Windows Release 120 tests, 21,743 passed checks, zero failures, one allowed skip; Debug CRT 120 tests, 21,744 passed checks, zero failures, one allowed skip. EBU archive preparer succeeded; external official-file job skipped by design. Release allocation coverage is partial, Debug CRT stronger but scoped.
- [Saturation Audit #1](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46318559031): 864 coherent-tone configurations, 1,769,472 double-sample comparisons with independent NumPy convolution; max error 1.5543122344752192e-15 (tolerance 2e-10), zero cases outside tolerance. Worst nonharmonic residual RMS x2=0.0506584738998872, x4=0.00758733645899268, x8=0.0018787282753738356; all 288 cases per factor lower than raw. Not total alias energy or a continuous-frequency bound.
- Same audit ASan/UBSan standalone: core 16,559, FIR 82, controls 68, compensation 631, engine 144 checks; 17,484 total, zero failures. No whole-plugin/host/thread sanitizer claim.
- [Paired benchmark #1](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46317728147) and [#2](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46318170884) succeeded; #1 median case mean time reduction 5.41% Windows / 18.25% Linux. No isolated saturation deadline misses in #1; one candidate analysis miss. [DSP Performance #6](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46318915694) passed. Not DAW CPU measurements.
- Owner supplied FL Studio screenshot showing active Tape, Auto Gain on, x2 and 112 samples at revision 8fda208e436e, confirmed matching PR #3 temporary integration commit, then reported correct operation in response to export/preset validation question. This is owner-reported smoke evidence, not independent exhaustive validation; no detailed CPU/drop or export files supplied.

## Release gates
- [x] Implement and review saturation, compatible state and UI.
- [x] Pass pre-version Windows CI, independent sweep, standalone sanitizer and performance jobs.
- [x] Owner FL Studio smoke confirmation.
- [x] Prepare version 0.5.0 metadata and synchronize documentation.
- [ ] Pass versioned candidate CI and review resulting VST3.
- [ ] Explicit owner approval and merge PR #3; record merge SHA.
- [ ] Create Phase 6 branch from approved merge, not before.

Remaining limitations: no physical analog emulation, no programme LUFS normalization, no total alias suppression or real-time/EBU certification. Concurrent host CPU, multi-instance RAM, cross-host validator, complete sanitizer and fuzzing coverage remain open. True Peak underestimation must be addressed before ceiling guarantees. See TECHNICAL_DEBT.md. No DSP changes in this version bump.

## Approved merge
Builds #47/#48 and performance #7/#8 passed before owner-approved merge of PR #3 at 71e3bef65cb99b8be83778877ca65c236117c62a. Post-merge Build #49 and performance #9 passed. Phase 6 branch created at the exact merge commit. No public release or tag created. Earlier pending text records the candidate stage.
