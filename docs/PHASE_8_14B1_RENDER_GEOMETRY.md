# Phase 8.14b.1 — spectral ribbon and exact path reuse

Prior Windows mixed 24-band native stress baseline: mean 17.963 ms, P95 28.750 ms, P99 31.762 ms, maximum 33.952 ms; 74/120 paints exceed 16.67 ms; effective/spectral/programme all observed in 120/120 frames. No new native timing measured in this increment.

Source review identified avoidable per-paint reconstruction of the selected spectral target/live fill and dashed target stroke, and both effective response paths. Replace the spectral fill's independent adjacent quads by a single perimeter: forward base vertices, reverse cut vertices, close. Monotone x and nonnegative screen-space thickness ensure equivalent winding interiors, retaining all original FFT-bin/viewport-edge vertices, including degenerate and clipped regions. For n=4098 vertices the old fill emits 5*(n-1)=20485 path commands including closes; the new fill 2*n+1=8197 (about 60% fewer commands). This is a geometry-operation count, not a measured frame-time improvement. Native rasterization/antialiasing equivalence remains to be inspected. Invalid/nonfinite/out-of-order geometry fails closed.

Reuse the two independent spectral path entries only when the selected slot, active bin count and all active cut values match exactly. Invalidate on accepted base graph result or graph bounds/sample rate/viewport/vertical range changes. Cache dashed target stroke; live trace uses same stroke style as before. Effective L/R path caches invalidated on new accepted result and geometry changes. Existing freshness/visibility/selection guards remain; no temporal throttling, FFT reduction, DSP or parameter changes. Cache lives on message thread, uses two fixed cut arrays plus retained JUCE paths, and transient bounded ribbon storage. Cache memory and actual raster cost not measured.

Add opt-in profiling windows for band, spectral, effective and programme drawing, spectral/effective cache hit/miss counters. Each drawing mean is per call over latest 240 samples, not total time per frame (band draws particularly frequent). These measurements include path construction when necessary and paint calls, and do not cover every paint operation. Total mixed frame statistics retain original 120-frame fixture; follow-up native snapshots test unchanged accepted geometry reuse and viewport invalidation separately.

## Actual verification
GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror: 1,908,213 ribbon checks plus 13 profiler checks, all PASS; same under ASan/UBSan with leak detection and halt on UB. Ribbon tests verify emitted vertices, trace, capacity and invalid cases, 280 deterministic randomized geometries from 2 to 4098 points, clipped/zero-thickness/repeated x cases and area equality with the trapezoid sum. Geometry tests do not execute JUCE paint. Exact local tested hashes: ribbon ad036311bf7db1d030f46c1f0c1085318d3bc1aa; ribbon test bbd1658242d1fac3f13ce55e590d6c37114c86d7; profiler 341318d79aa5df5cade8bc14e2296eb8774bd23a; profiler test 77b1060dfe50ea8c0772e169076c0c83d851cab0.

Reproduce from repository root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/eq/fineq_spectral_ribbon_test.cpp -o ribbon-test
./ribbon-test
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/eq/fineq_render_profiler_test.cpp -o profiler-test
./profiler-test
```

Native JUCE build and updated EQPanelRenderTests pending Windows execution. Compare total mixed paint mean/P95/P99/max and frame coverage against baseline; no guarantee of 60 FPS yet. Use per-call profiling to guide further optimizations, not guesses. No main merge, version change, Actions or standalone FineQ pin change.
