# FineQ — Undo/Redo (first graph integration)

Baseline: Windows preview Build #82, 1d4115c. Keep its artifacts as the 8.11e6 test reference; no merge or new Actions requested.

The message-thread-only bounded history stores up to 64 actual EQ preset before/after snapshots per editor. No DSP, latency reserve or serialized plugin state changes. No-op edits retain redo; a new committed edit after undo truncates the redo branch. Detect mismatched current snapshots and clear stale history. Replay uses the existing applyEQPreset(target, expected) path; rejected replays do not advance the cursor. Exact post-replay capture is checked. This is conservative stale-state detection, not an atomic lock against simultaneous host automation (the pre-existing preset application API has that limitation).

First integration: creation, mode changes, wheel adjustment and group drags (one transaction on gesture termination), Undo/Redo buttons in the preset row; Ctrl/Cmd+Z, Ctrl/Cmd+Shift+Z and Ctrl/Cmd+Y when the graph itself has keyboard focus. Other edits (sliders, inspector, preset load, A/B recall, phase and bypass) are not yet tracked; observed EQ parameter divergence clears the timeline. View-only settings are not part of history. History is editor-session-only. Selection, preset identity and A/B slot metadata are not replayed; factory label becomes Custom after successful replay.

Validation:
- Exact header blob c8f0e609854e53ec674d536045f46269b9c1e04e and test blob 2cdb73b6f3699e8b43cddd13743e684803b7b558 compiled locally with GCC 14.2.0, C++17 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off, 31 checks passed. ASan/UBSan with leak detection and halt-on-error also passed all 31.
- Registered as headless suite 44; full suite not rerun this iteration.
- Exact EQPanel.h blob 31a31f3b1bc81edace2fc1b523966cb11adef3d9 passed GCC C++17 -fsyntax-only through PluginEditor.h with local JUCE 8.0.8 module headers and required plugin name definition. This is not a native linked build or a runtime test.
- Native graph regression assertions added in 470d53b (creation, group drag, exact parameter restore, stale external edit, button enablement); not yet compiled/executed.
- Remaining: full control/preset history, automation safety review (including simultaneous changes during capture), keyboard and native UI tests, full headless and native suite, Windows host verification. No change to main.
