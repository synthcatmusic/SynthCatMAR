# SynthCat Mastering Toolkit

JUCE 8 / C++17 / CMake VST3 mastering plugin. **Work in progress: Phase 1 of 12.**

## Status

| Phase | Content | State |
|------:|---------|-------|
| 1 | Project skeleton, parameters, routing, GUI shell, test harness | Implemented. Linux build and 86 checks verified. Windows/MSVC not yet verified. |
| 2-12 | Chain architecture, LUFS/true peak, analyzers, saturation, limiter, dynamics, dynamic EQ, reference/A-B/delta, full UI, presets/assistant, release | **Not started** |

What the Phase 1 plugin actually does: input gain, output gain and a click-free global bypass (20 ms crossfade),
sample-peak meters with hold/clip indicator, state save/restore, mono + stereo, reported latency 0.
It is **not** a mastering plugin yet.

### Verified (Ubuntu 24.04, g++ 13, JUCE 8.0.8)
- `SynthCatTests`: 11 tests / 86 checks pass (unity bit-exactness at 44.1-192 kHz and block sizes 1-10000, gain accuracy,
  smooth ramps, bypass without clicks, denormals/silence, block-size independence, state restore incl. corrupt data,
  zero heap allocations inside `processBlock`, plus a self-check of the allocation counter).
- Linux VST3 builds, exports `GetPluginFactory`, and JUCE's VST3 helper enumerates it (`moduleinfo.json`).

### NOT verified
- Any Windows / MSVC build (JUCE 8 does not support MinGW, so it cannot be cross-compiled from Linux).
- The editor has never been displayed on screen.
- Loading in REAPER, FL Studio or Ableton Live.
- `.github/workflows/build.yml` and `scripts/build_windows.bat` are untested.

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
(copy to `C:\Program Files\Common Files\VST3\`). JUCE 8.0.8 is downloaded automatically (needs internet on first
configure); to use a local checkout pass `-DSYNTHCAT_JUCE_DIR=path\to\JUCE`.

## Build (Linux, for development and CI)
```
sudo apt install build-essential cmake ninja-build libasound2-dev libx11-dev libxrandr-dev libxinerama-dev \
                 libxcursor-dev libxext-dev libgl-dev libfreetype-dev libcurl4-openssl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target SynthCatTests
./build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests
```
`SynthCatTests` runs only the project's own tests (category `SynthCat`); pass `JUCE` as argument to run JUCE's internals.

## Licensing
JUCE 8 is AGPLv3 or commercial. Distributing this plugin closed-source requires a JUCE commercial license.
