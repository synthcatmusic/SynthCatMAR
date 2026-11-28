# SynthCat Mastering Toolkit

JUCE 8 / C++17 / CMake VST3 mastering plugin. **Work in progress: Phase 3 of 12 (v0.3.0).**
See `CHANGELOG.md`, `docs/ARCHITECTURE.md`, `docs/MEASUREMENT.md` and `docs/ALLOCATION_TRACKING.md`.

## Status

| Phase | Content | State |
|------:|---------|-------|
| 1 | Skeleton, parameters, gain/bypass, peak meters, GUI shell, tests | **Validated** on Windows x64 and in FL Studio (v0.1.0) |
| 2 | Reorderable module chain, latency-compensated bypass, versioned state, stricter test runner | **Validated** on Windows x64: both CI jobs pass (commit fa29140), tested in FL Studio. **v0.2.0 is the validated baseline** |
| 3 | BS.1770 / R 128 loudness, LRA, true peak, sample peak, RMS, crest factor, clipping counters, history, reset | Implemented. Linux build and tests verified; **Windows/MSVC validation pending** |
| 4-12 | Spectrum and stereo analysis, saturation, limiter, dynamics, dynamic EQ, reference/A-B/delta, full UI, presets/assistant, release | **Not started** |

### What the plugin does today
Input gain, output gain, a click-free global bypass, input/output sample-peak bars and, new in 0.3.0, a **loudness panel** that measures the
plugin's output: Integrated / Short-term / Momentary LUFS, Loudness Range, maxima, RMS, sample peak and true peak with hold, crest factor,
clip and inter-sample-over counters, a 10-minute loudness history graph, RESET, AUTO-RESET ON PLAY and an adjustable OVER THRESHOLD.
Metering is read-only and never changes the audio. It is **not** a mastering plugin yet: there is no processing module besides the two gain stages.
Total reported latency: 0 samples.

### Verified in this environment (Ubuntu 24.04, g++ 13, JUCE 8.0.8)
- `SynthCatTests`: **82 tests, 1268 checks, 0 failures, 1 skipped.** The skipped test is the evaluation of the *official* EBU files, which were not available here (reported as SKIPPED, never as passed).
  All 40 tests inherited from 0.1.0/0.2.0 still pass (their 888 checks became 902 because the frozen-ID table grew).
- Loudness agrees with an independent NumPy reference to < 1e-5 LU (integrated, M, S) and 1.5e-4 LU (LRA); K-weighting reproduces the BS.1770 table to 1e-12; EBU Tech 3341/3342 cases regenerated from the specification pass at the EBU tolerances. Details and caveats: `docs/MEASUREMENT.md`.
- Mutation check: deliberately breaking the loudness / true-peak / clipping code makes 19 tests fail.
- Metering CPU: 0.4 - 1.1 % of one core (stereo, 44.1 - 192 kHz).
- The editor renders off-screen (see `docs/images/editor-0.3.0-offscreen-render-linux.png`); Linux VST3 builds, exports the VST3 entry points and reports version 0.3.0.

### NOT verified yet
- MSVC / Windows build of 0.3.0, the three CI jobs, loading in FL Studio / REAPER / Ableton Live, and how the new GUI looks on Windows.
- The official EBU test files and ITU-R BS.2217 material (a harness is in place; job `windows-ebu-official-files` tries to download the EBU set, URL unverified).
- Measurement limitations listed in `docs/MEASUREMENT.md` (mono/stereo only, not a certified BS.1770-5 implementation, true peak is an estimate).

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
Output: `build\SynthCatMasteringToolkit_artefacts\Release\VST3\SynthCat Mastering Toolkit.vst3` (copy to `C:\Program Files\Common Files\VST3\`).
JUCE 8.0.8 is downloaded automatically on first configure; use `-DSYNTHCAT_JUCE_DIR=path\to\JUCE` for a local checkout.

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
| 2 | no tests ran, no assertion ran, or a sub-test asserted nothing without being marked skipped (also: bad option) |
| 3 | tests were skipped and `--fail-on-skip` was given |

Skipped tests are listed explicitly at the end of the output. The first line states the allocation-tracking coverage of the build.
Environment variables: `SYNTHCAT_EBU_TEST_DIR` (folder with the unzipped official EBU WAV files), `SYNTHCAT_SCREENSHOT_DIR` (save off-screen editor renders as PNG).

## Reference implementation
`python3 tools/reference/make_golden.py > Source/Tests/ReferenceData.h` regenerates the golden values from an independent NumPy/SciPy implementation
(needs numpy, scipy, pyloudnorm); `tools/reference/kweight_check.py` checks the K-weighting design against the BS.1770 table.

## Project layout
```
Source/PluginProcessor.*        processor: chain, metering, state, latency reporting
Source/PluginEditor.*           editor (left: gain and level meters; right: loudness panel)
Source/Parameters.h             parameter IDs (frozen) and layout
Source/DSP/Chain/               module chain (Phase 2)
Source/DSP/LoudnessMeter/       K-weighting, gating histogram, BS.1770 / R 128 meter
Source/DSP/TruePeakMeter/       true-peak interpolator
Source/DSP/ClippingDetector/    clip and inter-sample-over counters
Source/DSP/Metering/            MeteringEngine, snapshot, history
Source/State/                   versioned state serialisation
Source/GUI/                     theme, meters, loudness panel, components
Source/Tests/                   runner, policy, allocation tracker, EBU bench, suites, reference data
tools/reference/                independent reference implementation (Python)
docs/                           ARCHITECTURE, MEASUREMENT, ALLOCATION_TRACKING, images
.github/workflows/build.yml     Windows CI: windows-vst3 and windows-tests-debug-crt (unchanged), windows-ebu-official-files (experimental)
```
Empty folders under `Source/DSP` and `Source/GUI` are placeholders for later phases.

## Licensing
JUCE 8 is AGPLv3 or commercial. Distributing this plugin closed-source requires a JUCE commercial license.
The official EBU test files are not included; obtain them from https://tech.ebu.ch/loudness.
