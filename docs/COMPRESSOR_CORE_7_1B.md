# Phase 7.1b — extended scalar compressor tests

Owner reported Builds #53 and #57 green; push-run results have not been independently verified in this increment. Base feature/phase-7 f7015ea. No changes to the runtime core, plugin routing, parameters, version, or main.

New standalone suite: 80 curve configurations, 54 attack/release/rate combinations, thresholds -80/-42/-18/0 dBFS, ratios 1..40, hard and soft knee including 0.01 dB, gain/output monotonicity, unity ratio, continuity, closed-form time constants, reset, invalid/clamped settings, finite extremes, sign invariance, and 32768 samples with deterministic randomized settings every 127 frames. Compare scalar execution against arbitrarily partitioned scalar execution with the same sample-indexed control changes (not a host block automation test).

Local GCC C++17 -O2 strict warnings: 14,474,502 assertions passed. ASan/UBSan -O1: same count passed, no reported diagnostics. Header blob verified against a47bbc0309d3d693818b114d5f00f2ad1f7b42f1. New Linux job added to existing full build workflow to execute original Python reference, new standalone tests and both under sanitizers. CI not yet verified.

No allocation instrumentation, measured CPU, actual concurrent use, host automation, stereo/RMS or full-plugin sanitizer claim. Tests use dynamic storage outside the core. Next: detector modes and stereo linking, with separate specifications and tests.
