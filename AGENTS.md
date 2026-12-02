# SynthCat Mastering Toolkit — development rules

Owner approval is required to merge a phase into main. Keep the repository private; never publish source, binaries, assets or fixtures without authorization. Develop on phase branches and preserve commit history. Do not silently change existing parameter IDs, plugin codes, saved-state compatibility, module identities or approved requirements.

Use C++17, JUCE 8.0.8 (upgrade only deliberately), CMake and VST3 x64. Primary host validation: FL Studio on Windows 11; also test REAPER and Ableton Live where possible. Maintain Linux build/test support.

Audio callback: no dynamic allocations, locks, waits, file or network I/O; no GUI access. Prepare storage in advance, handle variable block sizes, mono/stereo and sample rates 44.1/48/88.2/96/176.4/192 kHz. Keep expensive analysis off the callback; use bounded, race-free communication, report drops explicitly. Never silently alter audio in measurement mode. Preserve bypass continuity and host latency reporting.

Add objective tests and independent references for new DSP. Never weaken a test to pass CI; report omissions and limitations. Separate synthetic fixtures, original external fixtures and host tests. Do not redistribute restricted EBU materials. Do not claim certification or superiority without evidence.

Read docs/ROADMAP.md, docs/DSP_SPECIFICATION.md, docs/UI_DESIGN.md, docs/LOCALIZATION.md, docs/VALIDATION.md and docs/TECHNICAL_DEBT.md. Existing architectural and measurement documents remain authoritative for implemented behavior. Implement one reviewable increment at a time; version only when a phase is ready for validation.

Current milestone: v0.5.0 merged into main at 71e3bef65cb99b8be83778877ca65c236117c62a after owner approval of PR #3. Build #49 and DSP performance #9 passed. Develop Phase 6 only on feature/phase-6. Preserve existing meter until replacement accuracy, performance and integration are verified; no true-peak ceiling claims until validated. Standalone detector work uses focused CI; full Windows validation before integration/merge.

Phase 6 milestone: v0.6.0 integration candidate on feature/phase-6; pre-version Build #51 and focused audits passed, owner FL Studio smoke evidence recorded. Versioned CI and remaining DAW gates pending; do not merge or create Phase 7 from main until explicit owner approval. Preserve existing meter and documented finite reconstruction limitations.

Phase 7 RC1: main v0.6.0 at 9f70e1a; development on feature/phase-7 only. Default factory SELECTABLE with multiband bypassed, Minimum Phase/Minimum Latency; Live Switch opt-in experimental. Preserve the existing plugin code and parameter IDs. Windows CI and real-host validation before explicit owner approval of merge. No public release or tag.

Phase 7 RC1 evidence (2026-12-02): Build #63 `a6be1d1` Windows Release/Debug CRT and compressor gates passed; strict owner-run Windows official EBU passed. See docs/PHASE_7_RC1_VALIDATION.md. Remote EBU download remains HTTP 403. Draft PR only until remaining host gates and owner approval. Do not upload official fixtures, owner logs or screenshots to a public repository. Existing repository visibility is not changed by this closeout.

Phase 7 integration approved by owner on 2026-12-02 for PR #5. Remove editor RC1 suffix, preserve all DSP/parameter identities and commit history. After actual merge, main is the Phase 8 base; no Phase 8 implementation or release/tag automatically. Owner-reported host acceptance is not independently measured evidence. Remaining technical debt stays open; repository visibility unchanged.

Signal Chain patch candidate v0.7.1-RC1 on feature/signal-chain from v0.7.0 merge 9a8344d. UI-only access to existing routing engine, no DSP, parameter or state changes. Do not merge before validation and owner approval; no tag or release.

v0.7.1 integration explicitly approved by owner on 2026-12-02 after reporting all DAW checks passed. Build #68 c5c1317 is the validated candidate. Remove only the RC1 display suffix and consolidate documentation before merge. SynthCat is the owner's artist/brand; SynthCat Mastering Toolkit (SMT) is the product; preserve existing plugin identity and IDs. Start future Phase 8 from the actual merged main revision only; no automatic tag, GitHub Release, visibility change or Phase 8 implementation.
