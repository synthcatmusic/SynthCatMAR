# v0.4.0 — Phase 4 integration record

Prepared 2026-11-29 from the audited Build #24. Version and documentation changes only; no DSP, plugin identity, parameter IDs, state schema, dependency or workflow changes in the candidate commit. The repository stays private. No merge, tag or public release until explicitly approved.

## Baseline
Build #24 ([run 46289622611](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46289622611), commit `62f4b71e2d35a6790aab36e0d83b8d99ce4c4a07`, 2026-11-29) passed Windows x64 Release (104 tests, 4081 checks, 0 failures, 1 allowed external EBU omission) and Debug CRT (104 tests, 4082 checks, 0 failures, 1 allowed external EBU omission). Release allocation tracking is partial (operator new only); Debug uses the CRT allocation hook. The Python archive preparer passed six tests. The official-file Windows job was skipped by design. The owner reported successful FL Studio operation and supplied a screenshot bearing the audited build revision, with live spectrum and zero reported drops. The earlier audition and preference checks were owner-reported on Builds #22 and #23 respectively. This is baseline evidence, not execution of the new version-bump commit.

| Independent evidence | Outcome |
|---|---|
| Original EBU corpus, identical meter DSP | 64 WAV, 118/118 comparisons |
| Direct DFT probe | 144 configurations, 1152/1152 checks |
| Active-frame transfer | 10/10 isolated checks; ASan/UBSan and TSan without diagnostics in recorded scenarios |

See [audit](PHASE_4_AUDIT.md) for the actual scope, reproducibility and remaining risks. The full official-file Windows job was not run and six original corpus files are outside the harness scope. No certification claim.

## Candidate merge checklist
- [x] Feature implementation and audited Build #24 regular CI.
- [x] Owner-reported FL Studio audition, state persistence and audited-build smoke check.
- [x] Prepare v0.4.0 metadata and synchronize current documentation.
- [x] Candidate Release and Debug CRT jobs and archive-preparer passed on Builds #25 and #26; external fixture omission documented.
- [x] Owner installed and demonstrated v0.4.0 in FL Studio; visible revision 5b3c6fb9c4f1 matches the temporary PR validation merge commit. Binary manifest was not independently inspected in this closeout.
- [x] Owner explicitly approved PR #2 merge after being informed of remaining limitations.
- [x] Merge to main: `40af0fe726c6991b4d355efa39ea0899d82fa32a`. Builds #25/#26 passed before merge; post-merge Builds #27/#28 were in progress at Phase 5.1 preparation. No tag or public release created.

## Deferred engineering work
[Technical debt](TECHNICAL_DEBT.md) remains open, notably True Peak accuracy before Phase 6, full Windows GUI/multi-instance profiling, cross-host validation and wider sanitizer/security coverage. Passing the regular CI does not close those tasks. Phase 5 is planned after consolidation; no new saturation implementation is part of this candidate.

## Consolidation
[PR #2](https://github.com/synthcatmusic/SynthCatMasteringToolkit/pull/2) merged with full history on 2026-11-29. [Build #25](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46291510674) and [Build #26](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46291550264) passed ordinary jobs. Phase 5 branch created at the actual merge commit. Historical candidate text above describes the pre-merge state.
