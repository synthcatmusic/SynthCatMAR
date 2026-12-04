# Phase 8.11 — native consolidation C

Baseline exact owner archive 35c0488 with the verified one-line EQPanel portability fix from abc6483. Only documentation and standalone host probe changed in a5e4af6; plugin binary unchanged. Reused the successful native CMake build with JUCE 8.0.8, Clang 17, Linux x86-64, selectable multiband, automatic EQ, Release (-O1 requested; JUCE config adds -O3), Xvfb.

Native SynthCatTests build exposed two compile failures in unsigned expectEquals instantiations: JUCE's String insertion of unsigned int is ambiguous. Explicit int casts for bounded band indices/counts in FineQSketchTests.cpp and FineQBandModelTests.cpp preserve assertion semantics. Compiled all 55 project test translation units. First full category run, directly linked against the plugin shared code archive with the same allocation linker wraps while official CMake target was compiling: 251 executed sections reported, 479455 checks passed, 1 failed, 1 skipped. Only failure: ProcessorSmokeTests allocation-tracker self-check, operator new was not counted. Clang -O3 standalone reproduction with actual AllocationTracker.cpp and linker wraps: original new float[256]/unused store/delete[] returned count 0; explicit volatile function-pointer calls to operator new/operator delete returned 1. Corrected the self-check without changing the tracker or processBlock zero-allocation criteria.

Official CMake SynthCatTests target subsequently linked successfully. Rebuilt after correction and ran with no concurrent compilation:
```sh
cmake --build build-native --target SynthCatTests --parallel 2
xvfb-run -a /path/to/SynthCatTests --fail-on-skip --allow-missing-ebu
```
Actual final runner summary: Tests: 251; Checks passed: 479456; failed: 0; Skipped: 1; RESULT: PASS (exit code 0). Only skip: official EBU WAV corpus not available (SYNTHCAT_EBU_TEST_DIR unset). All executed native tests passed, including FineQ render, preset manager, identity, global history, band audition, Spectrum Grab, Sketch, state and processor integration. No change to production DSP, parameter contract or allocation instrumentation. New locally compiled test blobs: FineQSketchTests.cpp e4990ac1cb18c2f5b3d170813a71850b198b8c0b; FineQBandModelTests.cpp 8559272e2a3dc3572e19e27abe54dda4c7926e1d; ProcessorSmokeTests.cpp 1fbf055b45f0ea33537dd876491b6da076d23133. 71 headless tests previously passed on exact 35c0488 (production DSP unchanged).

Offscreen mixed 24-band render with live programme and effective response: first run during compilation mean/P95/P99/max 12.078/20.960/32.599/47.927 ms, 10/120 paints beyond 16.67 ms. Official rerun without compiler workload: 10.638/13.465/15.546/16.848 ms, 1/120 beyond 16.67 ms, refresh mean 0.152 ms. Stationary bank rerun paint mean/P95/P99 5.995/9.092/9.092 ms. This measures paint durations, not sustained displayed frame rate, and is hardware/load dependent. No hard realtime guarantee.

Actual VST3 automation processing independently passed (a5e4af6; docs/MAR_VST3_AUTOMATION_PROBE.md). 924/926 flags, five parameter IDs exercised with host input queues and real audio; 14376 samples total PDC unchanged. No general sample-accurate, all-control modulation, or commercial host guarantee.

Remaining acceptance: Windows build, user DAW recording/playback/recall, actual displayed frame cadence and official EBU corpus. Full Linux native test gate passed with explicit EBU exception; do not describe Windows/DAW as passed. No Actions requested, no main merge. No new product feature scope in this consolidation.
