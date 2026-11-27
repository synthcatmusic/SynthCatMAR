# SynthCat Mastering Toolkit

JUCE 8 / C++17 / CMake VST3 mastering plugin. **Work in progress: Phase 2 of 12 (v0.2.0).**
See `CHANGELOG.md` for history and `docs/ARCHITECTURE.md` for the design.

## Status

| Phase | Content | State |
|------:|---------|-------|
| 1 | Skeleton, parameters, gain/bypass, peak meters, GUI shell, tests | **Validated** on Windows x64 (GitHub Actions) and in FL Studio (v0.1.0 baseline) |
| 2 | Modular reorderable chain, latency-compensated per-module bypass, versioned state, stricter test runner | Implemented. Linux build and tests verified; **Windows/MSVC validation pending** |
| 3-12 | LUFS/true peak, analyzers, saturation, limiter, dynamics, dynamic EQ, reference/A-B/delta, full UI, presets/assistant, release | **Not started** |

### What the plugin does today
Input gain, output gain, a click-free global bypass, sample-peak meters, and it reports the total chain latency (currently 0)
to the host. It is **not** a mastering plugin yet. Phase 2 added the engine that future modules plug into; no module
other than the two gain stages exists, so the UI shows no reorder or per-module controls on purpose.

### Verified in this environment (Ubuntu 24.04, g++ 13, JUCE 8.0.8)
- `SynthCatTests`: **40 tests, 888 checks, 0 failures, 0 skipped.** This includes the 11 regression tests carried over from 0.1.0.
- Mutation check: deliberately breaking the engine (instant reorder, missing latency compensation) makes 8 tests fail; the original passes.
- Linux VST3 builds, exports the VST3 entry points, JUCE's VST3 helper instantiates it, `moduleinfo.json` reports 0.2.0.

### NOT verified yet
- MSVC / Windows build of 0.2.0 and the new CI job `windows-tests-debug-crt` (experimental, allowed to fail).
- Allocation tracking on MSVC (Release coverage is partial; see `docs/ALLOCATION_TRACKING.md`).
- Loading 0.2.0 in FL Studio, REAPER or Ableton Live; loading a state saved by 0.1.0 in a real host.
- The editor has not been displayed from this environment (it is unchanged from 0.1.0).

## Build (Windows 10/11, Visual Studio 2022, CMake >= 3.22, git)
```
scripts\build_windows.bat
```
or manually:
```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target SynthCatTests --parallel
build\Source\Tests\SynthCatTests_artefacts\Release\SynthCatTests.exe
cmake --build build --config Release --target SynthCatMasteringToolkit_VST3 --parallel
```
Output: `build\SynthCatMasteringToolkit_artefacts\Release\VST3\SynthCat Mastering Toolkit.vst3`
(copy to `C:\Program Files\Common Files\VST3\`). JUCE 8.0.8 is downloaded automatically on first configure;
use `-DSYNTHCAT_JUCE_DIR=path\to\JUCE` for a local checkout.

## Build (Linux, development / CI)
```
sudo apt install build-essential cmake ninja-build libasound2-dev libx11-dev libxrandr-dev libxinerama-dev \
                 libxcursor-dev libxext-dev libgl-dev libfreetype-dev libcurl4-openssl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target SynthCatTests
./build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests
```

## Test runner
`SynthCatTests [category] [--fail-on-skip]` runs the project's own tests (category `SynthCat`).

| Exit code | Meaning |
|---:|---|
| 0 | all checks passed |
| 1 | at least one check failed |
| 2 | **no tests ran, no assertion ran, or a sub-test asserted nothing without being marked skipped** (also: bad option) |
| 3 | tests were skipped and `--fail-on-skip` was given |

Skipped tests are listed explicitly at the end of the output (`[SKIP]` lines and a "Skipped tests (NOT run)" section);
a test must call `skip("reason")` to be skipped, a silent early return is flagged as an error. The first line of the output
states the allocation-tracking coverage of the build (Full / Partial).

## Project layout
```
Source/PluginProcessor.*        processor: registers modules, state, latency reporting
Source/PluginEditor.*           editor (unchanged since 0.1.0)
Source/Parameters.h             parameter IDs (frozen) and layout
Source/DSP/Chain/               ModuleChain, ProcessingModule, DelayLine, GainModule
Source/State/                   versioned state serialisation
Source/GUI/                     theme, meters, components
Source/Tests/                   test runner, policy, allocation tracker, test modules, suites
docs/                           ARCHITECTURE.md, ALLOCATION_TRACKING.md
.github/workflows/build.yml     Windows CI (unchanged job + experimental Debug-CRT job)
```
Empty folders under `Source/DSP` and `Source/GUI` are placeholders for later phases.

## Licensing
JUCE 8 is AGPLv3 or commercial. Distributing this plugin closed-source requires a JUCE commercial license.
