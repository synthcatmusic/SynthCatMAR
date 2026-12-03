# Phase 8.10b — EQ advanced inspector (experimental)

## Implementation

Native JUCE code, extending the 8.10a EQPanel. Four inspector pages in a scrollable side panel, leaving the graph and its existing band controls visible. No new parameter IDs, changes to DSP algorithms, factory defaults, or latency policy. The inspector binds 34 existing fields: 15 band fields, 14 spectral region fields and 5 global fields. Band selection follows the graph/band selector; the spectral region has its own 24-entry selector. Both selections are editor-local. Parameter changes use existing RangedAudioParameter IDs, normalized conversion, complete host gestures for discrete edits and open/close gestures for slider drags. Switching page/band/region, hiding the panel or destroying it ends gestures. Updates reflect APVTS via the existing 30 Hz UI refresh, with no direct DSP access. The controls remain experimental/non-automatable as registered; not sample-accurate automation.

- Band: Stereo/Left/Right/Mid/Side, Shelf S, order (the stored filter-order parameter, not a universal dB/oct label). In mono only Stereo/Left are selectable. Notch/Band Pass snap to even order and All Pass to integer order. Other shapes retain existing half-order range; effectiveness is determined by the DSP shape.
- Dynamic: enable, Internal/Pre/External source, Peak/RMS, threshold, ratio (:1), knee, attack, release, signed dynamic range, RMS time, Auto Threshold and Auto Timing. Enabling dynamic mode is blocked for unsupported shapes and Linear Phase; disabling remains possible. Choosing phase can still request an incompatible configuration; existing controller reports Rejected/Needs prepare. No silent preset repair. Analog dynamic restrictions/fallback are unchanged.
- Spectral: independent region enable/source, low/high Hz, prominence, ratio, max cut, gate, attack/release, stereo link %, radius/guard/smoothing bins. Only the edited boundary is clamped when crossing its partner, likewise guard/radius. Region enable does not automatically enable global spectral engine. Nyquist policy remains in DSP decoder. Frequency values above current Nyquist may be requested; DSP clamps/ignores them as documented in 8.9c.
- Engine: Linear resolution and partition, Spectral global enable, FFT length and overlap. Latency budget remains in top row; controller rejects incompatible requests without changing active latency. The existing base-response graph and selected active dynamic delta remain unchanged. No input/output programme spectrum or new spectral overlay yet.

## Evidence (Debian 13, GCC, JUCE 8.0.8 source supplied by user)

* `eq_inspector_test.cpp`: 261,709 assertions, optimized `-O3 -Wall -Wextra -Wpedantic -Werror`, PASS; ASan/UBSan same 261,709 assertions, PASS. Tests cover every pair of band/region indices, ten shapes, three phases, placement in mono/stereo, order rounding, paired spectral limits and unchanged partners, defaults, invalid indices/nonfinite input, and accepted order edits via the real fixed-host decoder. These assertions are not distinct audio signals or GUI test cases.
* Existing `eq_graph_test.cpp` optimized executable: 151,694 assertions, PASS (unchanged model/test source from 8.10a). Latest-wins worker 65 results / 2,064 requests (scheduling dependent).
* Syntax compilation of `PluginEditor.cpp` and expanded `EQPanelRenderTests.cpp` against real JUCE 8.0.8 headers, with generated CMake/version/BinaryData declarations supplied for syntax only: PASS. Actual APVTS/UI execution is not proven. Expanded native tests exercise band 24 vs band 1, spectral region 12 independently of band 24, spectral boundary/guard clamp, global engine controls and all four pages at the three existing editor dimensions. Native tests NOT EXECUTED: missing Linux development libraries. No real screenshot, UI timing/scroll/gesture simulation, VST3 link, Windows/DAW validation, or new audio benchmarks. No remote changes or GitHub Actions.
* Cumulative installer still uses original exact commit/clean branch preflight. It copies new GUI headers and reference test/documentation. Archive-based anchor check is not execution of git preflight.

Reproduce from cumulative package root:

```sh
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/eq/eq_inspector_test.cpp -o inspector_test
./inspector_test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. tools/reference/eq/eq_inspector_test.cpp -o inspector_san
./inspector_san
```

Install from reviewed base using cumulative `apply_8_9a.py` dry run then `--apply`, with `SYNTHCAT_EXPERIMENTAL_EQ_AUTO=ON` for native build. No change to main. Next 8.10c: programme spectrum input/output analyser and subsequent real editor validation.
