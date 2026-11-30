# Phase 7.1e3 — offline Linux integration validation

Base 44a3b01cb3f1e2244a6fc8752976c86962231e11, version 0.6.0. The owner supplied JUCE 8.0.8 source ZIP, the feature/phase-7 source ZIP (archive commit 47d568fe7513a26d9581a75ae1e19b6d0c811c39), and Debian amd64 development packages to enable offline compilation without Actions. Debian 13.3, GCC 14.2.0, CMake 3.31.6, Ninja, JUCE 8.0.8; Release with -O2 -DNDEBUG, two parallel build jobs. CMake used the local JUCE source and generated juceaide successfully. Web browser and curl disabled by project configuration. No repository sources modified for the environment. The local archive comparison found only the limiter test portability fix already in 44a3b01 and the StateTests.cpp correction in this commit; no missing archive files.

## Build and regression results

- Shared code static library built and linked successfully.
- SynthCatTests built and linked (exit 0).
- First complete suite under Xvfb with --fail-on-skip --allow-missing-ebu: 135 registered tests, 24303 checks passed, 1 failed, 1 allowed skip, exit 1. The sole failure was a stale six-module count after malformed state restoration. The new compressor adds a seventh module to StateRig (including two probes). Corrected the expected count and strengthened the test to check exact order preservation after each invalid load. No DSP, existing tolerances or skip policy changed.
- Rebuild and complete rerun with the corrected test: 135 registered tests, 24307 passed checks, 0 failed, 1 allowed skip, exit 0. Official EBU files not available (SYNTHCAT_EBU_TEST_DIR unset), not a conformance pass.
- Registered compressor subtests: default warm bypass, zero added latency, analytic linked DC compression and bypass alignment (9 checks); current/legacy state and order round-trip (12); active mono/stereo automation and allocation tracking (8). All 29 passed. Linux linker-wrapped malloc/calloc/realloc plus operator new coverage; no allocations detected in tested scenarios, not a universal real-time guarantee.
- Existing GUI offscreen regression passed under Xvfb; nine PNG captures generated. Compressor-specific GUI is not implemented yet.
- SynthCatMasteringToolkit_VST3 Release built successfully (exit 0), x86_64-linux .so and generated moduleinfo.json (version 0.6.0, SDK 3.7.12). Binary not published. No external DAW/pluginval validation or Windows/MSVC/Debug CRT results yet.

Local tested Git blob for StateTests.cpp: 2f8d0a1915430ad59569bc67a99623b2f1472634. LimiterProcessorTests.cpp: ed6dcbb62c33c1d8b8e7711b795cdf718403782c. Single [skip ci] commit on feature/phase-7; no workflow dispatch, PR, release or main merge. Next: compressor GUI and genuine GR telemetry, retain Windows and real host gates before phase release.
