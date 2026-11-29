# SynthCat Mastering Toolkit — development rules

Owner approval is required to merge a phase into main. Keep the repository private; never publish source, binaries, assets or fixtures without authorization. Develop on phase branches and preserve commit history. Do not silently change existing parameter IDs, plugin codes, saved-state compatibility, module identities or approved requirements.

Use C++17, JUCE 8.0.8 (upgrade only deliberately), CMake and VST3 x64. Primary host validation: FL Studio on Windows 11; also test REAPER and Ableton Live where possible. Maintain Linux build/test support.

Audio callback: no dynamic allocations, locks, waits, file or network I/O; no GUI access. Prepare storage in advance, handle variable block sizes, mono/stereo and sample rates 44.1/48/88.2/96/176.4/192 kHz. Keep expensive analysis off the callback; use bounded, race-free communication, report drops explicitly. Never silently alter audio in measurement mode. Preserve bypass continuity and host latency reporting.

Add objective tests and independent references for new DSP. Never weaken a test to pass CI; report omissions and limitations. Separate synthetic fixtures, original external fixtures and host tests. Do not redistribute restricted EBU materials. Do not claim certification or superiority without evidence.

Read docs/ROADMAP.md, docs/DSP_SPECIFICATION.md, docs/UI_DESIGN.md, docs/LOCALIZATION.md, docs/VALIDATION.md and docs/TECHNICAL_DEBT.md. Existing architectural and measurement documents remain authoritative for implemented behavior. Implement one reviewable increment at a time; version only when a phase is ready for validation.

Current milestone: v0.4.0 merged into main at 40af0fe; v0.5.0 integration candidate on feature/phase-5 (PR #3), awaiting versioned CI and explicit owner approval. Do not start Phase 6 until approved merge. Read docs/ANALYSIS.md and docs/PHASE_4_RELEASE.md before Phase 5. Treat Build #24 as audited baseline, not evidence that a later commit passed. Do not start Phase 5 from an unapproved merge or assign True Peak ceiling guarantees without validation.
