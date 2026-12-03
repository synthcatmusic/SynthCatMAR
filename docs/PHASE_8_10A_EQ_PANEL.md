# Phase 8.10a — first native EQ panel (experimental candidate)

## Implementation

`Source/GUI/Modules/EQPanel.h` is a real JUCE Component, not a web mockup. The cumulative installer attaches an EQUALIZER / EQ tab to the existing processing navigation and the chain's requested order. It appears only when the automatic EQ parameter layout exists (`eq_latency_budget`); all experimental factory options remain off by default. `setEQVisible` and `refreshMetersNow` support native render tests. No changes to the DSP algorithms, APVTS IDs or plugin codes/version. The two older experimental EQ variants have no panel in this increment.

* Log-frequency grid 10 Hz to min(30 kHz, 0.499 Fs); ±30 dB graph. All enabled bands and the selected disabled band have numbered, colour-coded handles. Select via graph or the 24-entry selector; enable with the selected-band toggle. All bands initially disabled and EQ local bypass initially on. Drag horizontally for frequency; vertically for gain on Bell, Shelf and Tilt shapes. Other filter shapes drag horizontally only. Frequency edits are clamped to the graph maximum; existing out-of-range parameter values are not silently changed. Sliders and text entry expose frequency, gain and Q; shape selection covers all ten existing shapes. Gain is disabled for non-gain shapes. Selecting an incompatible notch/band-pass/all-pass order explicitly sets order 2; tooltip documents this. Dynamic-incompatible shapes and Linear All Pass are disabled in the menu; other incompatible parameter combinations can still be rejected by the controller.
* Phase choice, budget choice and local bypass are attached to existing APVTS parameters. Selected-band edits call the parameter's `beginChangeGesture`, `setValueNotifyingHost` and `endChangeGesture`, rather than writing raw atomics. Graph/slider drags open gestures and close them on mouse-up, deselection, hiding or destruction. Ordinary edits use complete gestures. Existing 10 ms control polling, fixed-latency policy and structural transitions still apply; gesture support is not sample-accurate automation. Dynamic and spectral editing controls, shelf slope/order and L/R/M/S controls are deferred to 8.10b; no new parameter IDs.
* `EQGraphModel.h`: 321 log-spaced frequency samples. Requested base curves come from the existing `EQResponsePreview` (actual designed FIR combined response in Linear, ideal per-band target). Combined L/R curves are row-power magnitudes `sqrt(|H_LL|²+|H_LR|²)` and `sqrt(|H_RL|²+|H_RR|²)` for uncorrelated equal-power inputs, not actual gain for arbitrary coherent stereo material. Mono uses H_LL. A single worker owns expensive curve computation, coalesces pending requests latest-wins, and hands completed results to UI with a mutex only on UI/worker threads. In-flight work is not cancelled. A prior completed curve at the same sample rate/channel count may be drawn dimmed while a newer one is computed. Plot uses fixed sampling and may underresolve narrow notches/peaks. No FIR design or curve evaluation in paint or in the audio callback. Worker join can wait for an in-flight calculation at panel destruction. No UI/render or full-chain timing benchmark yet.
* GUI polls APVTS raw atomics and consumes the existing display mailbox at nominal 30 Hz when the panel and editor are showing; hidden tab stops its timer; hidden host editor skips refresh. No direct access to DSP bank objects. Requested response, controller status, active phase/latency, structural transition pending and selected active dynamic delta are distinguished. Local bypass explicitly labelled. Before a live snapshot, preview assumes 48 kHz stereo. No real-time programme spectrum, measured audible response, or dynamic gain curve yet. Initial and reset telemetry are not treated as ongoing gain measurements. A single editor/telemetry reader is assumed per processor, as in 8.9f.

## Evidence

GCC 14.2.0, Debian 13; actual JUCE 8.0.8 source from supplied archive.

| Test | Result |
|---|---|
| `eq_graph_test.cpp` optimized `-O3 -Wall -Wextra -Wpedantic -Werror` | 151,694 checks; PASS |
| Same test, ASan and UBSan | 151,695 checks; PASS |
| TSan concurrency subset | 146 checks; PASS, no reported races |
| Latest-wins test | 2,064 requests per execution, including 64 individually verified rate/channel updates; 65/66/80 completed results respectively (scheduling-dependent) |
| Graph geometry | 6 rates 8–384 kHz; coordinate/gain inverse, endpoint clamps and Nyquist |
| Graph response | 24 rate/channel/phase combinations; compare samples with existing verified preview; mono and left-only isolation; independent M/S row-power formula; invalid Linear All Pass and mono placement |
| Cumulative installer edit functions | 8 modified base files on disposable supplied repository archive; all anchors matched |
| Native JUCE syntax | `PluginEditor.cpp`, `PluginProcessor.cpp`, `EQPanelRenderTests.cpp`: PASS, using real 8.0.8 headers, generated macro and BinaryData declarations supplied for syntax only |

New native `EQPanelRenderTests.cpp` is registered in the test CMake target. It checks default absence, selected band 24 APVTS controls/other-band isolation, asynchronous curve availability, control bounds and offscreen snapshot dimensions at 880×560, 1000×580, 1400×800; optional PNG output uses `SYNTHCAT_SCREENSHOT_DIR`. **Not executed.** Linux development packages (including FreeType/XRandR/ALSA) are not available in the current container. No real editor render, VST3 link, gesture simulation, APVTS native execution, audio listening, MSVC or DAW validation in this increment. Archive lacks Git metadata; actual installer edit functions exercised, but exact clean-branch preflight not executed on a git checkout. No remote writes or GitHub Actions. No new audio callback or UI benchmark.

## Reproduction

Run in the cumulative package:

```sh
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/eq/eq_graph_test.cpp -o graph_test
./graph_test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -pthread -I. tools/reference/eq/eq_graph_test.cpp -o graph_san
./graph_san
g++ -std=c++17 -O1 -g -fsanitize=thread -fno-pie -no-pie -pthread -I. tools/reference/eq/eq_graph_test.cpp -o graph_tsan
./graph_tsan concurrent
```

Install on exact clean reviewed `feature/phase-8` base `bb4b17bee6a0d6c3ebdec88f5e53636f9cac8b11` or dedicated `feature/phase-8-*` branch. Current cumulative `apply_8_9a.py` includes former probe patches, so do not run the old standalone `apply_8_9b_probe.py` afterward. Dry run then `--apply`. Build with `SYNTHCAT_EXPERIMENTAL_EQ_AUTO=ON` using the existing CMake/JUCE environment. Review the diff before commit; do not merge main. Next 8.10b: dynamic/spectral controls and per-band placement/order/slope, then 8.10c programme analyser and graphical validation. Consolidate only after native build and user acceptance.
