# Phase 8.10d — EQ preview source consolidation (not a release)

## Scope

- Presentation-only ratio conversion for the compressor and the three multiband ratios. `Source/State/RatioText.h` is shared by the parameter callbacks. Displays `1:1`, `2:1`, `4.25:1`, `40:1` with no unnecessary zeroes; accepts numeric and ratio input. For limited-length host strings, falls back to numeric text without a dangling colon (very short buffers can truncate numeric precision). Existing host labels, IDs, version hints, numeric ranges, increments and defaults are unchanged. Existing JUCE SliderAttachment uses the parameter's getText/getValueForText callbacks; editor tests now assert this for both panels. No DSP or state-schema changes in this increment.
- Cumulative installer includes ratio edits and explicitly checks factory EQ parameter count, presence of EQ module, automatic budget ID and default bypass. With selectable multiband (78 parameters), automatic EQ adds 824 for 902 total. Historical count remains exact when EQ is disabled. Prior test expectations for ordinary constructors are unchanged. No factory flag default changed.
- New offline `--base-archive` installer mode verifies the exact supplied ZIP SHA-256, revision comment and all 428 extracted file contents, and rejects missing, additional or modified files. Regular Git mode retains original exact HEAD/clean phase branch checks. Archive metadata is not independent authentication of a remote commit. The provided full source snapshot is a separate local candidate; no Git history, no commit or push.

## Executed evidence

- Actual JUCE 8.0.8 juce_core compiled and linked for `compressor_ratio_text_test.cpp`: PASS 59,886 checks, all 3,901 legal ratio steps and limited-length representations, numeric/ratio round trips. This tests the real text helper, not full AudioParameterFloat or APVTS runtime.
- Fresh integrated archive dry-run and apply: PASS, 428 base files verified, 10 files edited, 90 copied. A modified base was rejected. Two ratio base Git blob hashes match the previously reviewed values. No remote verification in this increment.
- Syntax-only with real JUCE 8.0.8 headers: processor, editor, EQ parameter registration, historical ThreeBandProcessorTests and EditorRenderTests, all 10 EQ native test sources (15 distinct translation units). Generated CMake plugin macros and BinaryData declarations were provided for syntax checking; this is not a link or execution. Automatic EQ factory flag and expected parameter count set explicitly for this check.
- Fresh optimized integrated-tree programme analysis regression: PASS 19,050,523 checks; includes schedule-dependent concurrent frame count. C++17, GCC, -O3 -ffp-contract=off. No new sanitizer or performance measurements in this increment.
- Actual CMake Release configure with VST3/tests and automatic EQ enabled: FAILED building JUCE juceaide. Missing `ft2build.h` and `X11/extensions/Xrandr.h`; pkg-config also reports missing ALSA, fontconfig and OpenGL development metadata. No VST3 binary, runtime UI, APVTS persistence or DAW validation. Full configure log included separately in cumulative package.

## Reproduction

Use the source snapshot (already integrated), or apply the overlay once on a clean verified base. Do not apply the historical probe or ratio installer separately. The cumulative installer incorporates them.

```
python apply_8_9a.py /path/to/clean/phase-8
python apply_8_9a.py /path/to/clean/phase-8 --apply
# Offline alternate, only on the exact extracted supplied ZIP:
python apply_8_9a.py /path/to/extracted/phase-8 --base-archive /path/to/SynthCatMasteringToolkit-feature-phase-8.zip --apply
```

Windows (Visual Studio 2022, PowerShell, from integrated source directory; requires JUCE 8.0.8 source and VS C++ workload):

```
cmake -S . -B build-preview -G "Visual Studio 17 2022" -A x64 -DSYNTHCAT_JUCE_DIR=C:/path/to/JUCE-8.0.8 -DSYNTHCAT_EXPERIMENTAL_EQ_AUTO=ON -DSYNTHCAT_BUILD_TESTS=ON -DSYNTHCAT_BUILD_VST3=ON
cmake --build build-preview --config Release --target SynthCatTests --parallel
$env:SYNTHCAT_SCREENSHOT_DIR = "$PWD/screenshots-preview"
& ./build-preview/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests.exe --fail-on-skip --allow-missing-ebu
# Only proceed if the test executable returns 0; official EBU corpus is a separate gate.
cmake --build build-preview --config Release --target SynthCatMasteringToolkit_VST3 --parallel
```

Linux: configure equivalent with `-G Ninja -DCMAKE_BUILD_TYPE=Release`, local JUCE source and development dependencies; use Xvfb for graphical tests. Ratio helper alone can run without GUI:

```
J=/path/to/JUCE-8.0.8/modules
g++ -std=c++17 -O1 -DNDEBUG -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_USE_CURL=0 -DJUCE_WEB_BROWSER=0 -I"$J" -I. -pthread tools/reference/eq/compressor_ratio_text_test.cpp "$J/juce_core/juce_core.cpp" "$J/juce_core/juce_core_CompilationTime.cpp" -ldl -lrt -o ratio_test
./ratio_test
g++ -std=c++17 -O3 -ffp-contract=off -pthread -I. -ISource tools/reference/eq/eq_programme_test.cpp -o programme_test
./programme_test
```

## Before distribution or merging

Keep project version 0.7.1 and original plugin codes for now; candidate is not v0.8.0. Because the plugin ID remains identical, do not install on top of the approved VST3 without a backup. The experimental EQ is bypassed by default; enable it for host tests. Confirm full test runner, APVTS restore, GUI screenshots, ratio controls, PDC, dynamic/external routing, spectral capture, latency-budget and live edits, CPU/GUI responsiveness. A future remote push may automatically trigger workflows; no remote writes or Actions performed here. Do not merge main without owner approval. Do not publish private source or assets. Advanced features after preview remain pending.
