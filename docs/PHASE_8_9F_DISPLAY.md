# Phase 8.9f — EQ display data and response preview (experimental)

## Scope

First UI-facing increment. `EQDisplayTelemetry.h` adds a fixed-size triple-buffer mailbox: one audio/lifecycle producer, one UI reader. No APVTS changes, parameter IDs, factory options, plugin version, remote writes or CI runs. `AutomaticEQBridge` publishes the current bank about 30 times per second of processed audio, at its existing block boundaries (up to 64 samples apart from nominal cadence), plus initial prepare and reset. `EQHostModule`, `AutomaticEQHostController` and the cumulative installer expose `SynthCatProcessor::readEQDisplay(EQDisplaySnapshot&)`. Caller supplies storage and retains the last valid snapshot if no new one is available. Single reader only, no concurrent readers; never retain pointers into engine internals. Quiescent prepare/destruction required. Revisions and sample clock restart on prepare; reset clears detector states but leaves the stream clock running. No GUI painting in the audio callback.

The snapshot contains sample clock/rate, channel count, fixed latency, structural current and transition target revisions, current bank kind and phase mode, and incremental adopted revision where applicable. These are **not** accepted-control revision or ramp completion; pending structural requests that are not yet adopted as target are not included. It also contains each active dynamic band's actual detector level, requested delta, smoothed delta, applied total gain, adaptive threshold and learned flag. Spectral telemetry contains last completed frame counter, bin/channel counts, effective source and peak attenuation per region, plus combined nonnegative attenuation in dB per bin/channel. `frames==0` means no completed spectral frame; only the declared bin/channel extents are meaningful. No spectral data in a non-spectral bank. Dynamic source selection is not exposed as an effective-source claim: the detector may be interpolating its sources.

These are readings from the current bank, before output padding, not the audible crossfade mixture or the post-bypass chain output. Reset/prepare snapshots are not live measurements. The processor access is gated by active-stream status. UI should clear its cached data when the stream stops or prepares again. No full post-EQ programme FFT is published here; spectral attenuation is NOT the signal spectrum. The existing AnalysisWorker is separate. EQ-specific input/output spectra, selected-band editing, current settled coefficient curve and native graphical panel remain subsequent tasks.

`EQResponsePreview.h` is a separate, non-real-time helper: construct from a validated **requested** `FixedEQConfiguration` and sample rate/channel count, then query individual band response or the combined 2x2 transfer matrix `[LL, LR, RL, RR]`. The complex IIR response preserves filter order and noncommuting L/R/M/S placements. Analog uses the anchored design only for supported static gain shapes; dynamic bands retain Minimum Phase and unsupported static shapes retain their existing minimum-phase design. Linear per-band curves are unwindowed targets; the combined matrix is the actual designed symmetric/windowed FIR response, evaluated by cosine summation with common bulk delay phase removed. Dynamic band curves show stationary base gain, not the current modulated response. Spectral dynamics and reserved latency are excluded. This is not a complete host configuration validator, and it must not be used in the audio callback: FIR preparation/evaluation can be expensive. In the future panel, cache and build expensive curves off the UI/render thread; use requested parameters for editing handles and distinguish from active measurements.

## Validation (local GCC, JUCE 8.0.8 headers)

* `eq_display_test.cpp` optimized: 1,601,343 checks, 390 mailbox snapshots observed, 1,000 bridge callbacks and 41 UI snapshots; PASS.
* ASan/UBSan: 3,670,833 checks, 895 mailbox snapshots, 1,000 bridge callbacks and 39 UI snapshots; PASS.
* TSan concurrency subset: 2,304,079 checks, 562 mailbox snapshots, 1,000 bridge callbacks and 41 UI snapshots; PASS. 2,000 direct mailbox publications and 1,000 actual static bridge updates with separate control/audio/UI owners per execution. Counts depend on scheduling. This is not a TSan test of real APVTS restore or concurrent lifecycle changes.
* Curves: 24 combinations (4 rates x 2 channel counts x 3 modes), all ten minimum-phase shapes, direct impulse DFT for ordered stereo M/S+L configurations, independent sum over actual designed FIR taps, channel isolation, invalid query frequency rejection. Linear center is compared to the actual windowed design, not an arbitrary tolerance around ideal -12 dB: Low resolution at high sample rates may substantially soften a narrow target.
* Actual dynamic and spectral readings, initial and reset publication, bank transition tagging, 4096 samples reserved delay, stereo-linked bin attenuation, no duplicate read without publication. No separate measurement of actual post-crossfade output response.
* Repeated original automatic host controller (100,004 checks, 1,000 concurrent updates) and automatic bridge regression (756,152 checks, 2,000 concurrent publications, 40 structural revisions) after telemetry added; PASS. Counts vary with thread scheduling. Final metadata addition does not change processing.
* Existing `automatic_eq_allocation.cpp` with telemetry enabled: 204,800 stereo samples including structural edits and reset, zero ordinary new/new[] and delete/delete[] in marked audio region. Does not prove malloc-family/aligned allocation absence. No new callback benchmark.
* Applied all six cumulative installer edit functions on disposable extraction of supplied phase-8 archive and copied headers; GCC syntax-checked `PluginProcessor.cpp` using actual JUCE 8.0.8 with automatic factory enabled. Archive has no git metadata: installer git preflight was not run on it. No full JUCE/VST3 link, no actual APVTS or DAW execution, no MSVC validation. Existing factory remains opt-in OFF. No extra Actions minutes or repository mutation.

## Reproduction

```sh
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/eq/eq_display_test.cpp -o display_test
./display_test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -pthread -I. tools/reference/eq/eq_display_test.cpp -o display_san
./display_san
g++ -std=c++17 -O1 -g -fsanitize=thread -fno-pie -no-pie -pthread -I. tools/reference/eq/eq_display_test.cpp -o display_tsan
./display_tsan concurrent
g++ -std=c++17 -O3 -Wno-mismatched-new-delete -pthread -I. tools/reference/eq/automatic_eq_allocation.cpp -o display_alloc
./display_alloc
```

The historical installer name `apply_8_9a.py` is retained; use on an exact clean phase-8 checkout only, dry run by default. See 8.9e instructions for `SYNTHCAT_EXPERIMENTAL_EQ_AUTO=ON`. Next: native minimal EQ panel using this data, with clear requested vs active labels; actual spectrum, full host build and PDC remain gates.
