# Phase 7 RC1 — validation evidence (2026-12-02)

## Candidate provenance

- Tested commit: `a6be1d152b9acaee4c63c1ac7da7eadd7fd0ee8a` (`feature/phase-7`).
- [Build #63](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46779564613), VST3 artifact 15555693661, Release test executable artifact 15555758434, editor screenshots artifact 15556381648.
- Numeric VST3 version 0.7.0; editor v0.7.0-RC1. Main at `9f70e1a90767a1304be8b1099a30b2809b8f18e8` at record creation.
- Build #63 follows the stack-fixture fix and explicit compiler floating-point contraction policy; see [CI investigation](PHASE_7_RC1_CI_FIX.md). No DSP assertion tolerances relaxed.

## CI evidence

| Job | Actual result |
|---|---|
| windows-vst3 (Release) | PASS: 166 tests; 28,599 checks, 0 failures, 1 allowed external EBU omission; VST3/test executable uploaded |
| windows-tests-debug-crt | PASS: 166 tests; 28,589 checks, 0 failures, 1 allowed external EBU omission |
| compressor-core-tests | PASS including independent Python reference, exact stereo symmetry, ASan/UBSan |
| ebu-preparer-tests | PASS, 9 tests |
| windows-ebu-official-files | FAIL: HTTP 403 during archive download, before official-file tests executed |

The overall CI run remains red because of the external download. This record does not change or waive that result. The ordinary Windows test policy explicitly permits only the missing external corpus; the owner run below does not permit any skip.

## Owner-run Windows official EBU evidence

The owner supplied the original local report from the Build #63 validation kit. Its SHA-256 (original UTF-8 BOM/CRLF bytes) is:

`40bc678f9e0343709cc91ae7c5f9978dd619dd8515786bb878ac44f0d337447b`

The original report is retained outside this repository; no owner raw log, screenshots or EBU material are uploaded. Reported run date UTC: 2026-12-02. Provenance fields recorded in the report:

- Release test EXE SHA-256: `7f1a3fd78de786aa72004cc61a7c68e8dc495059198d21691560ed7c9f79201b`.
- Original EBU v5 ZIP SHA-256: `9cc500b4df83f7c21855c74dce795ef5209a752bf884253ae57d0ce512efb062`.
- Integrity OK; 70 WAVs extracted; 64 applicable files evaluated.
- Command: `SynthCatTests.exe --fail-on-skip`, with official fixtures and no missing-EBU exception.

Exact result lines from the report:

```text
Official EBU: 64/64 WAVs, 118 comparisons, 0 numerical failures, 0 missing, 0 invalid
Tests: 166   Checks passed: 28593   failed: 0   Skipped: 0
RESULT: PASS (exit code 0)
```

The report also records M/S/I -17.9933 LUFS for the -18 dBFS stereo 1 kHz calibration tone, and LRA deviation -0.00015 LU against NumPy at 48 kHz. The Release allocator probe has partial operator-new coverage; the separate Debug CRT CI job provides the CRT hook coverage. These are applicable mono/stereo Tech 3341 cases 1-5, 7-23 and Tech 3342 cases 1-6, not a formal EBU certification or multichannel coverage claim. Counts vary between toolchains/configurations; do not combine counts from distinct runs.

## Real-host evidence

Owner-supplied FL Studio Master insert screenshots show v0.7.0-RC1 / a6be1d152b9a, active Minimum Phase / Live (exp.) multiband, per-band meters and live gain-reduction history, and the conventional compressor with Punch preset. The footer displays 3436 samples / 77.91 ms, consistent with 44.1 kHz in Live mode. This is visual smoke evidence only; it is not an independent measurement of host PDC, acoustic transparency or export.

## Remaining acceptance checks

- [x] Build #63 Windows Release and Debug CRT.
- [x] Independent compressor reference and scoped ASan/UBSan.
- [x] Strict original-file EBU validation in Windows by owner (manual evidence).
- [x] FL Studio initial visual smoke.
- [ ] Repeat strict Linux integrated suite on the final compiler-policy tree (earlier local RC1 evidence predates that policy).
- [ ] FL Studio and REAPER: scan, saved-state recall, bypass, automation, measured PDC against aligned reference, offline export, listening and practical CPU/GUI responsiveness. Other hosts unverified.
- [ ] Full-plugin sanitizer/fuzzing and broader performance review remain limitations.
- [ ] Explicit owner approval before merge. No automatic tag, GitHub Release or public distribution.

Live Switch remains opt-in experimental, 5 ms crossfade can cause cancellation, and high-rate/small-buffer performance is not guaranteed. Minimum Phase/Minimum Latency and bypass remain defaults. Linear Phase cutoffs fixed at 180/2500 Hz. No formal certification or universal true-peak ceiling claim. Documentation-only closeout records the already tested candidate; it does not change source or executable.

## Owner approval — 2026-12-02
Following the request to check REAPER, state recall, PDC, export and listening, the owner replied that everything was in order and the project was ready for merging. This records owner-reported acceptance and explicit authorization to merge PR #5, not a detailed test matrix, measured PDC or independent host certification. The earlier acceptance checklist above is retained as historical evidence; final compiler-policy Linux integration repeat, detailed host measurements, full-plugin sanitization and remote EBU HTTP 403 infrastructure issue remain open. The editor suffix is removed for v0.7.0; source DSP, plugin IDs, parameters and numerical tolerances are unchanged. Final build results are not inferred from RC1 results. No public release or tag is authorized by this merge.
