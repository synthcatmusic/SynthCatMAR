# Phase 8.11c3 — frequency viewport candidate
Base c21c009; retains the validated full logarithmic axis as the common domain. New editor-only viewport provides 1–8x horizontal magnification, anchor-preserving zoom subject to axis limits, bounded pan, reset. Ruler drag up/down zooms, left/right pans; wheel on ruler zooms at cursor and double click resets. Node rendering/hit-testing, grid, response curves, input/output spectrum and spectral overlay share the transform. Offscreen nodes are not hit-tested, but selected group membership is retained. Creation maps view coordinates to the full log axis (contextual shape zones remain absolute-frequency zones); group drag scales normalized horizontal delta by span, with existing common limits. View state is session-only and writes no APVTS parameters. Resizing cancels active gestures. No DSP, preset schema, parameter identity or PDC changes.
 
Reuses 321 full-axis response/spectrum samples, clipped by the graph; magnification does not improve analysis/response resolution. Denser exact response resampling at narrow zoom is a later performance/accuracy task. Standalone GCC C++17 strict warnings and ASan/UBSan each passed 111106 checks on the exact new header and test source. Reproduce from repo root:
```
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -ISource/GUI/Modules tools/reference/eq/fineq_viewport_test.cpp -o fineq_viewport_test
./fineq_viewport_test
```
Native test authored for zoom anchor, pan, state/PDC preservation and creation at zoomed coordinate. Not executed yet; synthetic event dispatch, rendering, UI performance and real-host validation remain pending for c2/c3. No new Actions requested; owner quota takes precedence. No main merge or release.
