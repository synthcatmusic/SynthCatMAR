# SynthCat Mastering Toolkit

JUCE 8.0.8 / C++17 / CMake VST3 mastering toolkit. **v0.7.1 — adaptive routing navigation, owner-approved integration (2026-12-02).** SynthCat is the artist/brand; SynthCat Mastering Toolkit (SMT) is the product. RC1 Build #68 passed Windows Release/Debug; owner reported all DAW checks passed and approved merging. Final metadata-only build verification remains distinct from RC1 evidence. No GitHub Release or tag.

See [CHANGELOG](CHANGELOG.md), [architecture](docs/ARCHITECTURE.md), [measurement](docs/MEASUREMENT.md), [spectrum and stereo analysis](docs/ANALYSIS.md), [validation](docs/VALIDATION.md), [Phase 4 audit](docs/PHASE_4_AUDIT.md), [technical debt](docs/TECHNICAL_DEBT.md) and [roadmap](docs/ROADMAP.md).

## FineQ development checkpoint — Build #86

On `feature/phase-8`, MAR includes the FineQ automatic EQ preview, with 24 static/dynamic/spectral slots, 212 factory presets, EQ Match and measured Auto Gain. Windows Release Build #86 passed 494,122 checks (zero failures; one missing official EBU corpus test skipped); the owner reports smooth operation in FL Studio. The exact validated source is [32e771d](https://github.com/synthcatmusic/SynthCatMAR/commit/32e771dfab482b72e8aaaeb175532cba795f770e). See the [baseline record](docs/FINEQ_BUILD_86_BASELINE.md) and [extraction / next-work plan](docs/FINEQ_STANDALONE_AND_MAR_NEXT.md). Not yet merged or released; the stable v0.7.1 description below remains historical.

## Signal Chain update (v0.7.1)
ANALYSIS and PROCESSING footer modes replace RETURN and the separate Signal Chain page. Fixed Loudness/Spectrum/Stereo tabs and horizontal draggable processor tabs share the existing visual style. The visible processing order is the requested DSP order; Input Gain, Pre-limiter Gain and Limiter stay anchored. Alt+Left/Right offers keyboard reordering; RESET ORDER restores registration order. Pending/transitioning/applied status remains visible in Processing. No DSP, latency, parameter IDs or state format changes. Build #68 passed and owner accepted DAW checks; see [UI design](docs/UI_DESIGN.md) and [validation](docs/VALIDATION.md).

## Status

| Phase | Scope | State |
|---:|---|---|
| 1 | JUCE/VST3 skeleton, parameters, gain, bypass, peak meters | Consolidated v0.1.0 |
| 2 | Modular chain, latency, state and tests | Consolidated v0.2.0 |
| 3 | Loudness, LRA, true/sample peak, RMS, crest factor, clipping and history | Consolidated v0.3.0, with documented limitations |
| 4 | Spectrum and stereo analysis, temporary audition, persistent display settings | Consolidated in main (PR #2; Builds #25 and #26 passed) |
| 5 | Four saturation models, oversampling and integration | Consolidated v0.5.0 (PR #3) |
| 6 | Lookahead true-peak limiter, controls, history, presets | Consolidated v0.6.0 |
| 7 | Stereo compressor, transient shaper, three-band dynamics | v0.7.0; owner-approved integration; RC1 Windows and EBU passed |
| 7.1 | Reorderable processing tabs, fixed analysis tabs, adaptive names | Owner-approved; Build #68 passed |
| 8–12 | EQ, reference/A-B/delta, UI/localization, presets/assistant, release | Planned |

### What the plugin does today

- Input/output gain, sample-peak bars, smooth global bypass and modular routing foundation. Reported total latency at supported rates: 1416 + round(0.020 × sample rate) samples, including warm bypass (2298 samples at 44.1 kHz; 2376 at 48 kHz).
- Loudness panel: Integrated / Short-term / Momentary LUFS, LRA, RMS, crest factor, peak holds, clipping/ISP counters, rolling loudness history, reset, auto-reset and adjustable over threshold.
- Spectrum: six FFT lengths (1024–32768), four periodic windows, independent PRE/POST L/R traces and BOTH overlay, logarithmic 20 Hz–20 kHz axis bounded by Nyquist, bin-spacing label, temporal power averaging, fractional-octave display smoothing and raw peak hold.
- Stereo: normalized cross-energy correlation, side-energy width, R−L balance, M/S vectorscope, manual/automatic zoom and fading trails, negative-correlation prompt.
- Temporary Mid or Side audition in dual mono, after the measurement taps. Stereo is the default; return to Stereo before exporting. Host-declared offline processing disables audition, but real-time exports may not be detectable.
- Harmonic saturation: Tube, Tape, Transformer and Clean; x2/x4/x8 oversampling, live factor transitions, drive, mix, character, intensity, output, optional reference RMS Auto Gain, DC filtering and theoretical transfer/harmonic previews. Bypassed by default.
- True-peak limiter: separate 8x detector and reconstruction guard, interpolated warm lookahead anchors 0/1/2/5/10/20 ms, ceiling, release, link, pre-limiter gain, drive and output trim. Default bypass; live aligned peak/GR history, 1/3/10 s zoom, freeze and eight response presets plus Custom. Final anchor before temporary monitor audition.
- Versioned state v3 saves parameters and analysis preferences, not measured history or temporary audition. Header displays configured version and Git revision.

Measurement itself does not modify audio. Explicit audition, active saturation and active limiting do. Bypassed processing retains its fixed delay; local limiter bypass retains aligned output trim, global bypass is aligned unity. Phase 7 adds bypassed-by-default dynamics modules; no EQ yet. The finite reconstruction guard does not guarantee arbitrary continuous-signal peaks, bypass/transition or monitor output. See [Phase 6 release record](docs/PHASE_6_RELEASE.md). Auto Gain matches a fixed AC-RMS reference, not programme LUFS; oversampling does not guarantee alias-free audio. See [SATURATION_HOST.md](docs/SATURATION_HOST.md) and [Phase 5 release gate](docs/PHASE_5_RELEASE_GATE.md).

- Phase 7 stereo compressor and transient shaper with controls, presets and history; three-band compressor with independent controls, Peak/RMS, Solo/Mute, crossover display, live meters and expandable gain-reduction history. Solo/Mute affect exported audio.
- Distribution factory now includes the selectable multiband, bypassed by default; Minimum Phase/Minimum Latency default. Linear Phase cutoffs fixed at 180/2500 Hz. Live Switch is experimental, adds the FIR delay in either mode, and may cause audible phase cancellation. Policy changes and Minimum Latency mode changes require host preparation (stop alone may not suffice). At 48 kHz, total latency is 2376 samples (IIR minimum latency) or 3592 samples (FIR or Live Switch).
- Multiband supports 44.1–192 kHz, block sizes 1–2048, mono/stereo; unsupported configurations bypass that module, not certification of the rest of the plugin. See [RC1 validation gate](docs/PHASE_7_RC1.md).

### Phase 7 validation

Previous 7.4.1 local Linux SELECTABLE Release: 165 subtests, 28,588 checks, zero failures or skips, 64 official EBU WAVs / 118 comparisons. Benchmark history 24/24 cases; dual engine still misses audio deadlines at high rates. These are pre-RC1 evidence. Build #63 Windows Release/Debug passed; owner-run Windows official EBU: 166 tests, 28,593 checks, 64/64 WAVs, 118/118 comparisons, zero failures or skips. The CI EBU download itself failed HTTP 403 before measurement. Owner FL Studio screenshots show the candidate processing audio; owner subsequently reported the checks in order and approved integration; detailed measurements, independent host verification and full-plugin sanitization remain undocumented or open. See the [RC1 validation record](docs/PHASE_7_RC1_VALIDATION.md). See [audit](docs/PHASE_7_4_AUDIT.md) and [corrections](docs/PHASE_7_4_1_CORRECTIONS.md).

### Phase 6 validation

Build #51 (run 46503016290, commit 283934e649f77cf503c16b34003ccd8b248dcd34): Windows Release 132 registered tests, 24194 checks passed; Debug CRT 132 registered tests, 24195 checks passed, full MSVC CRT allocation hook coverage. Zero failures; one allowed missing external EBU fixture in each suite. Python EBU preparer 6 tests passed; original-file job skipped by design. VST3 artifact 15420215757; editor captures 15419923866. These are pre-version results, not tests of the v0.6.0 candidate. Focused Linux audit #12 passed independent DSP and sanitizer tests. Owner FL Studio screenshots show active Smooth preset and -1.2 dBTP hold at -1 dBTP ceiling; this is partial smoke evidence, not comprehensive automation, PDC, export, CPU or cross-host validation. See [validation gate](docs/PHASE_6_VALIDATION_GATE.md).

### Historical Phase 5 validation

[Build #46](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46318915696) passed 120 tests in each Windows suite: 21,743 Release and 21,744 Debug CRT checks, zero failures, one allowed missing external EBU fixture each. [Saturation audit #1](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46318559031) passed 864 configurations / 1,769,472 sample comparisons (max absolute error 1.5543122344752192e-15) and 17,484 standalone ASan/UBSan checks. The owner supplied a FL Studio screenshot of PR #3 temporary integration revision `8fda208e436e` and reported correct operation including export. No independent host capture or CPU profiling. These were pre-version results; PR #3 subsequently merged with owner approval and Build #49 passed. See [release record](docs/PHASE_5_RELEASE.md).

### Historical Phase 4 validation baseline

Build #24 ([run 46289622611](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46289622611), commit `62f4b71e2d35a6790aab36e0d83b8d99ce4c4a07`, 2026-11-29) passed Windows x64 Release (104 tests, 4081 checks, 0 failures, 1 allowed external EBU omission) and Debug CRT (104 tests, 4082 checks, 0 failures, 1 allowed external EBU omission). Release allocation tracking is partial (operator new only); Debug uses the CRT allocation hook. The Python archive preparer passed six tests. The official-file Windows job was skipped by design. The owner reported successful FL Studio operation and supplied a screenshot bearing the audited build revision, with live spectrum and zero reported drops. The earlier audition and preference checks were owner-reported on Builds #22 and #23 respectively. This is baseline evidence, not execution of the new version-bump commit.

Independent local audit of the same metering source: 64 original EBU WAVs, 118 comparisons, zero failures. Direct DFT comparison: 144 configurations, 1152 checks, zero failures. Isolated snapshot-transfer stress passed ASan/UBSan and TSan. These are scoped engineering results, not formal certification, a full-plugin sanitizer run or proof of arbitrary-signal accuracy. See the [audit](docs/PHASE_4_AUDIT.md) and [release checklist](docs/PHASE_4_RELEASE.md).

## Build (Windows 10/11, Visual Studio 2022, CMake >= 3.22, git)
```
scripts\build_windows.bat
```
or manually:
```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target SynthCatTests --parallel
build\Source\Tests\SynthCatTests_artefacts\Release\SynthCatTests.exe --fail-on-skip --allow-missing-ebu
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
./build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip --allow-missing-ebu
```

## Test runner
`SynthCatTests [category] [--fail-on-skip [--allow-missing-ebu]]` runs the project's own tests (category `SynthCat`).

| Exit code | Meaning |
|---:|---|
| 0 | all checks passed |
| 1 | at least one check failed |
| 2 | no tests ran, no assertion ran, or a sub-test asserted nothing without being marked skipped (also: bad option) |
| 3 | an unallowed skip occurred with `--fail-on-skip` |

Skipped tests are listed explicitly at the end of the output. The first line states the allocation-tracking coverage of the build.
The regular Windows jobs allow the one missing external EBU fixture by combining both flags. Push and pull request CI also tests the Python archive preparer without downloading audio. The strict official EBU job runs only on explicit `workflow_dispatch` (Run workflow), requires the fixture, and runs with `--fail-on-skip` alone. A skipped external job is not an EBU pass. If the EBU server denies automated access, validate with an authorized local ZIP. See the [EBU preparation commands](docs/MEASUREMENT.md#official-ebu-test-files).

Set `SYNTHCAT_SCREENSHOT_DIR` to save off-screen editor renders as PNG.

## Reference implementation
`python3 tools/reference/make_golden.py > Source/Tests/ReferenceData.h` regenerates the golden values from an independent NumPy/SciPy implementation
(needs numpy, scipy, pyloudnorm); `tools/reference/kweight_check.py` checks the K-weighting design against the BS.1770 table.

## Project layout
```
Source/PluginProcessor.*        processor: chain, metering, state, latency reporting
Source/PluginEditor.*           editor: gain, loudness, spectrum, stereo and temporary audition
Source/Parameters.h             parameter IDs (frozen) and layout
Source/DSP/Chain/               module chain (Phase 2)
Source/DSP/LoudnessMeter/       K-weighting, gating histogram, BS.1770 / R 128 meter
Source/DSP/TruePeakMeter/       true-peak interpolator
Source/DSP/ClippingDetector/    clip and inter-sample-over counters
Source/DSP/Metering/            MeteringEngine, snapshot, history
Source/DSP/Analysis/            FFT, paired SPSC capture, worker, stereo and audition
Source/DSP/Saturation/          transfer models, polyphase FIR, controls, DC, Auto Gain and engine
Source/DSP/Limiter/             detector, lookahead bank, gain envelope, reconstruction guard, history, presets
tools/benchmark/                standalone DSP and paired performance comparison
Source/State/                   versioned state serialisation and display preferences
Source/GUI/                     theme, loudness and analysis panels, components
Source/Tests/                   runner, policy, allocation tracker, EBU bench, suites, reference data
tools/reference/                independent Python and standalone C++ reference probes
docs/                           specifications, analysis, audits, validation and release checklist
.github/workflows/build.yml     Windows CI: Release VST3, Debug CRT tests, EBU preparer; manual original-file validation
```
Empty folders under `Source/DSP` and `Source/GUI` are placeholders for later phases.

## Licensing
JUCE 8 is AGPLv3 or commercial. Distributing this plugin closed-source requires a JUCE commercial license.
The official EBU test files are not included; obtain them from https://tech.ebu.ch/loudness.

Adaptive tab labels keep full module names at comfortable widths and use SAT / COMP / TRANS / MB / LIM when necessary. Analysis labels can shorten to LUFS / FFT / STEREO. Full tooltips and accessible titles are retained; whole-tab horizontal paging appears only if compact names cannot fit. Future processors supply both labels. No changes to the chain itself.
