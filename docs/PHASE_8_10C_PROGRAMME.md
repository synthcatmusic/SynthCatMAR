# Phase 8.10c — EQ programme analyser (experimental)

## Implementation

* `EQProgrammeCapture.h`: automatic factory only, preallocated capture before and after the automatic EQ engine. Input is delayed by the actual reserved latency to align timestamps with the wet engine output. Programme taps are inside the module, before ModuleChain local/global bypass blending. This is not a measurement of the master output or of the bypassed path. No new parameter IDs, no change to processing delay, and no new audio-thread FFT. The audio capture remains active even when the analyser is hidden/off; Off only changes the display/worker submissions. Maximum supported callback segment 2048 (ModuleChain contract), reserve 20992. No initial prehistory is exposed; after reset wait for latency + a full window. Audio reset advances an atomic epoch; old snapshots are discarded. Three slots, one producer, one UI reader, latest-wins. No copies of completed frames on producer publication; bounded per-sample tap writes. The UI copies 64 KiB of samples per snapshot.
* Fixed 4096 sample periodic Hann FFT using the existing `DSP/Analysis/AnalysisCore.h` `SpectrumAnalysis` on an independent UI-owned worker, not inside `paint()` or the audio callback. Non-overlapping windows; stride=max(4096,ceil(fs/30)). At 48 kHz: 11.71875 Hz/bin, 11.71875 frames/s, 85.33 ms window. At 96 kHz: 23.4375 Hz/bin and frames/s; at 192/384 kHz frame rate capped at 30 Hz (gaps between windows). This is separate from Spectral Dynamics FFT configuration. Single pending request/result, latest-wins. Stereo arithmetic mean of channel powers (antiphase not cancelled); peak-amplitude dBFS, not PSD, loudness, or exact transfer function. Independent power smoothing with rise/fall time constants 40/150 ms, elapsed audio samples including skipped snapshots, reset on stream epoch/rate/channel changes. Peak pooling within log display intervals, interpolation fallback. Display 321 points, right dBFS axis 0 to -100, left EQ gain axis +/-30 dB. Programme view Off/Input/Output/Both, orange maximum channel spectral attenuation on EQ dB axis, grey input, cyan wet output; snapshot attenuation is from active bank before bypass, not measured input-output difference. UI expiry after 750 ms without a new accepted worker result, not a guarantee of transport detection. No new preset parameters; view options editor-local.
* Cumulative installer adds processor read/epoch API, existing EQ host module taps, panel controls and native test expansion. No remote changes. Automatic EQ still opt-in; factory default unchanged.

## Validation (local, actual executables)

- `eq_programme_test.cpp` optimized `-O3 -Wall -Wextra -Wpedantic -Werror`: **19,771,419 assertions, PASS**. 60 alignment configurations (six sample rates 8–384 kHz, mono/stereo, five delays 0/1/333/4096/20992), irregular blocks, reset, eight mono/stereo spectral calibration configurations, antiphase, -12.0412 dB known output attenuation, release smoothing, nonfinite input and floor. Real AutomaticEQBridge neutral test: 12 configurations (three phases, spectral enabled/disabled, mono/stereo), tolerance 2e-6 for aligned samples. Concurrent capture with 16000 blocks of 512, reset midstream, 1926 frames read; 128 latest-wins worker requests. Counts include per-sample assertions, not distinct tests.
- Full ASan/UBSan: **20,295,707 assertions, PASS**, 1990 concurrent snapshots read. TSan concurrency and latest-wins subset: **16,228,355 assertions, PASS**, 1981 snapshots read. Counts differ due to scheduling and deliberately excluded deterministic cases in TSan run.
- `eq_programme_allocation.cpp` optimized: zero ordinary `new/new[]` and `delete/delete[]` calls in 204800 stereo sample frames with actual AutomaticEQBridge and capture, static/hybrid/Linear High + 24 spectral regions, reset, structural transitions, final structural revision 4. Does not instrument malloc/realloc/aligned allocation or prove deadline performance.
- Generated installer edits on a local copy of the supplied base archive (8 files, anchor validation, no git preflight bypass in distributed installer). `PluginProcessor.cpp`, `PluginEditor.cpp`, `EQPanelRenderTests.cpp` syntax-only with actual JUCE 8.0.8 headers and supplied CMake/BinaryData declarations: PASS. The expanded native test feeds programme through processor, waits for spectrum, switches Off, and retains existing panel sizing checks. NOT executed. No new full plugin performance benchmark, visual screenshot, actual APVTS runtime/persistence, complete VST3 link or Windows/DAW validation. Linux development dependencies remain missing.

## Reproduction

Use the supplied cumulative source package and base archive; for the independent programme test set BASE_SOURCE to the original repository's `Source` directory (for existing `AnalysisCore.h`):

```sh
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -pthread -I. -I"$BASE_SOURCE" tools/reference/eq/eq_programme_test.cpp -o programme_test
./programme_test
g++ -std=c++17 -O1 -g0 -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -pthread -I. -I"$BASE_SOURCE" tools/reference/eq/eq_programme_test.cpp -o programme_san
./programme_san
g++ -std=c++17 -O1 -g0 -fsanitize=thread -no-pie -pthread -I. -I"$BASE_SOURCE" tools/reference/eq/eq_programme_test.cpp -o programme_tsan
./programme_tsan --concurrent
g++ -std=c++17 -O3 -pthread -I. tools/reference/eq/eq_programme_allocation.cpp -o programme_alloc
./programme_alloc
```

Install into exact reviewed clean `feature/phase-8` base using cumulative `apply_8_9a.py` dry run, then `--apply`; build with `SYNTHCAT_EXPERIMENTAL_EQ_AUTO=ON` for opt-in editor. No GitHub Actions used. Next: restore Linux development dependencies and execute native tests, review ratio display patch, consolidate on feature branch and build experimental VST3 for host testing.
