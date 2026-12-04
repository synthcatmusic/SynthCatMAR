# Phase 8.11e6 — focused native Linux validation

Build source: owner-supplied archive of 092cedd, JUCE 8.0.8, GCC 14.2, Release, experimental automatic EQ enabled. Local copy of generated Ninja manifest used without CMake auto-regeneration after the configured build stalled; no product source or build flags changed. VST3 linked successfully, moduleinfo.json generated, ELF x86-64, no missing dependencies reported by ldd. Product metadata remains SynthCat Mastering Toolkit 0.7.1.

Focused native runner links the compiled plugin shared-code archive and EQPanelRenderTests object, using Xvfb. It is not the full SynthCatTests executable. Initial run: 594 passed, 5 failed (contextual inspector); test selected a previously empty slot before configuration, which cleared graph selection. Explicitly select the configured node and assert selection, retaining all original assertions. Corrected test blob 8e6d832049f031b1669cb54a8f9712f526e25fe8, commit 6fba7d9. Rerun: 17 sections, 600 passed, 0 failed, 0 skips. Full stationary bank stress: 36 checks pass; offscreen paint mean 3.782 ms, P95/P99 5.221 ms, refresh mean 0.017 ms. These are short offscreen samples, not compositor FPS or DAW performance. No mixed-mode stress benchmark or Windows build yet.

During parallel native compilation a repeated headless run returned 41/42, eq_capture_lifecycle_test aborted with FAIL 249952. Isolated rerun passed, then 20 consecutive repeats passed, then full CTest returned 42/42, 5.27 s. Root cause of intermittent failure not established; retain for investigation rather than claiming resolution.

No new Actions requested, no merge or release. Full native test target, sustained presentation cadence, mixed dynamic/spectral performance and Windows validation still outstanding.
