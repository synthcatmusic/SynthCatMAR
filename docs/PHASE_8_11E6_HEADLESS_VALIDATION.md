# Phase 8.11e6 — headless validation evidence

Source baseline: 092cedd86436bfbc5313d494e141658ebc937fab. Owner-supplied branch archive extracted into a fresh local tree; the seven phase-changed file blob hashes match the connector results for this baseline. Debian 13.3, GCC 14.2.0, CMake/Ninja Release build, four parallel jobs.

- Fresh headless build: 84/84 build steps completed.
- CTest: 42/42 passed, zero failures, no skipped tests, 5.83 s wall time.
- Analyzer view/interpolation standalone: 109217 checks passed with strict C++17 -O2 -ffp-contract=off -Wall -Wextra -Wpedantic -Werror; same count under ASan/UBSan with leak detection and halt-on-error.
- Render profiler standalone: passed strict C++17 -O2 -Wall -Wextra -Wpedantic -Werror and ASan/UBSan with leak detection and halt-on-error.

This evidence validates the headless targets, not JUCE rendering or host performance. Native panel compilation, offscreen cache stress, mixed dynamic/spectral performance and real-host frame cadence remain outstanding. The owner-supplied dependency archive includes libasound2-data but not JUCE source. Direct Git access failed DNS resolution; JUCE 8.0.8 is required for native compilation. No new Actions requested. No merge, version bump, release or visibility change.

A nominal 60 Hz timer is not a measured 60 FPS guarantee. Offscreen paint timing is also not a display presentation measurement. The 33 ms transactional group parameter write limit remains unchanged.
