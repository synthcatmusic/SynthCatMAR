# Phase 8.11e6 — mixed validation and Windows preview gate

Source archive baseline 092cedd (product files unchanged in subsequent validation-only commits). Test source blob 6955182a731ac89348e14d030ff82f5002e65a3c matches local compiled bytes. GCC 14.2.0, Linux x86-64, C++17 -O2 -ffp-contract=off, pthread. Two configurations, 48 kHz stereo, blocks of 257 samples, 8 static / 8 dynamic / 8 spectral bands, FFT 2048 and 8192, overlap choice 1, reserve 12000 samples. 480 blocks/configuration, first half warm-up; 240 timed DSP calls and 39 fresh effective-response calculations per configuration. New telemetry is not guaranteed every poll; require at least 20 fresh snapshots. All 473977 checks passed both optimized and strict -Wall -Wextra -Wpedantic -Werror builds, and ASan/UBSan with leak detection and halt-on-error. CMake target registered as test 43; focused CTest 1/1 passed in 0.31 s. Not a rerun of all 43 suites.

First optimized run (milliseconds, mean/P95/P99/max):
- FFT 2048 audio 0.256368/0.351628/0.450767/0.49946; effective response 0.275023/0.468614/0.477747/0.477747.
- FFT 8192 audio 0.272708/0.501463/0.61275/0.627412; effective response 0.343401/0.436977/0.49259/0.49259.
Strict rerun:
- FFT 2048 audio 0.289378/0.446001/0.674425/2.3377; effective response 0.299129/0.582376/0.642767/0.642767.
- FFT 8192 audio 0.293849/0.562385/0.755827/0.789928; effective response 0.371174/0.484899/0.498009/0.498009.
Timings are informational, machine-dependent, and do not establish hard real-time guarantees or host FPS. The effective-response function was called directly, not timed end-to-end through its worker queue. No JUCE paint calls measured. The previous native build directory was not present in this session. The new 120-frame mixed offscreen test in 342074a is written but not compiled or run. The previously reported capture-lifecycle intermittent remains open.

Windows local preview procedure: use an up-to-date feature/phase-8 checkout, Visual Studio 2022 with Desktop development with C++, CMake, and either an extracted JUCE 8.0.8 directory or network access for FetchContent. From cmd in repo root:
```bat
set "SYNTHCAT_JUCE_DIR=C:\path\to\JUCE-8.0.8"
scripts\build_eq_preview_windows.bat
```
Existing script configures automatic EQ preview, runs native Release tests with fail-on-skip (official EBU only may be absent if SYNTHCAT_EBU_TEST_DIR unset), records screenshots, and builds VST3 if tests pass. Same VST3 identity as 0.7.1: back up stable bundle, do not install stale artifacts, test separately. Windows binary not produced or verified in this Linux session. No workflow explicitly dispatched. No merge or release.
