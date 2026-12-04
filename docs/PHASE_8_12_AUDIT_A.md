# Phase 8.12g-A — audit corrections and validation gates

Baseline 0ecbbc4; branch feature/phase-8 only. This is a partial audit, NOT consolidation or release approval.

## Corrections
- Updated the two independent VST3 probes from historical 926/924 to expected 927/925 total/automatable parameters, and extended actual VST3 input queues to drive EQ Auto Gain (-6 dB, neutral reset and bypass isolation). Every processed block retains the probe's latency assertion. Probes not executed in this session.
- Added single-audio-owner EQAutoGainTransport, observed once per host callback before ModuleChain subdivisions. The calibration token is held across segments; known stopped playback, offline processing, global bypass, observed routing transition, discontinuous timestamp or signed position overflow invalidate the take. New request clears the sticky fault. Hosts with no timestamps can only be checked for callback eligibility; stops without callbacks stall progress. Applied persistent gain still processes normally, including offline. This guard does not change host parameter IDs or PDC. Local EQ bypass, accepted revision and bank checks remain in EQHostModule; they are not a formal proof that every structural transition or simultaneous automation is rejected.
- Guard panel focus on isShowing, cancel only owned in-flight measurement token.
- Registered FineQMatchIntegrationTests.cpp: editor bounds at 880x560, 1000x580, 1400x800; raw input capture of deterministic broadband source and biquad-filtered reference, additive fit, disabled configured slot and gain preservation, stale proposal rejection, global Undo/Redo, PDC, aligned 1 kHz +6 dB EQ measurement, apply -6 dB and offline calibration rejection. Not compiled or executed.

## Executed locally
- Existing EQAutoGain core: 529 checks PASS, existing ASan/UBSan binary 529 PASS; local header and registered test Git hashes 7d6a34ac20f402d759857055ba730e6b25386373 and c8a9344f2f603aa39ebb2718880ad558c67f57e3.
- New EQAutoGainTransport: GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror 76/76 PASS; ASan/UBSan -O1 -g, leak detection, 76/76 PASS. Four block sizes, continuous positive/negative positions, seek, sticky invalidation, new generation, missing position, zero-length callback, overflow, ineligible/disabled tokens. Published header and registered test exact blob hashes verified: 28841b848cdd8573732c20b4b41309464a84f994, a8aa63e21ba852a1559fb34c3eb64fc78fd1dcf3.
- 605 checks per configuration across the two isolated test programs. No observed failures in those programs. These do not validate native integration or the entire phase.

## Outstanding blocking gates
- Complete branch checkout + JUCE 8.0.8 / native toolchain. Container ls-remote failed DNS (github.com); previous ZIP not available in mounted files or filename search. No Actions run requested.
- Full headless CTest (including phase 8.12c session and bridge), native Linux build, full native test runner with official EBU corpus, sanitizer/race and allocation checks; new GUI and integration sources must compile first. Real VST3 enumeration and automation probe, PDC and audio comparison, graphical screenshots/performance, Windows and actual DAW regression.
- Remaining limitations of the implemented design: additive correction from raw MAR input, Minimum Phase matching, RMS not LUFS, no reference import, repeat-pair UI guard is editor-lifetime only, completed captures remain in memory until recapture/prepare/release even when a project-state restore cancels active capture. Potentially refine these after a successful baseline build. No claim of full regression coverage, 60 FPS or release readiness.
- Preserve main, no merge/tag/release. Obtain current branch ZIP and JUCE/dependency bundle (or a user-authorized build environment), run the tests and repair any failures before consolidation.
