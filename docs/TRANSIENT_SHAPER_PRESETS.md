# Phase 7.2e — transient shaper factory presets

Base 1d76c5ba5833708e77e4a61dc5e1e91d2d12088a. Six original proposed starting points in existing host units (attack dB, sustain dB, mix %): Neutral (0,0,100), Mastering Punch (3,-1,75), Soft Attack (-4,0,100), Drum Definition (6,-4,75), Sustain Lift (0,4,75), Tight Tails (0,-6,100). All are within the existing 0.1 step parameter ranges. No listening validation or guarantee of musical suitability. Positive attack/sustain can increase peaks. Preserves local/global bypass, other modules, state format, parameter IDs, latency and audio algorithm. The preset menu writes only the three existing host parameters through individual begin/set/end gestures on the message thread, not an atomic multi-parameter transaction. Existing ramps apply. Match finite values within .001 host units, reflect Custom if no match, do not overwrite a pending asynchronous menu selection. The preset identity is derived from existing persisted values, not serialized separately. No new parameter or preset file format.

## Offline validation

Retained previous JUCE 8.0.8 Linux build, verified original panel and editor-test hashes against base, all four code blobs match tested local source. Strict standalone GCC C++17 -O2 and ASan/UBSan -O1 no-pie runs passed: six unique names/IDs, bounds, quantized host values, tolerance, custom/nonfinite and invalid ID checks. Incremental VST3 and SynthCatTests Release -O2 -DNDEBUG built successfully. A test-variable rename initially touched an unrelated limiter assertion and caused a compile error; reverted that unintended edit and rebuilt successfully, verified diff confined to the new subtest. Existing unrelated warnings remain. Test binary SHA-256 996963639b6501086e820407a741dc9cdf4bf9809040888ac3d7ed3740f19173; Linux VST3 ELF SHA-256 419c6b168898a0db789425abff274ea964c8e02dd73912f51910d36ea12dc31a.

Strict Xvfb suite with official EBU directory and --fail-on-skip: 146 registered tests, 24753 passed checks, 0 failures, 0 skips, exit 0. Official EBU 64/64 selected WAVs, 118 comparisons, 0 numerical failures/missing/invalid. New editor subtest 88 checks: six presets in both bypass states, existing compressor threshold preservation, custom reflection, saved state recall, pending asynchronous selection and bounds at two editor sizes. Five existing navigation checks after the new begin are counted in the new subtest rather than the previous one; no prior assertions removed. Snapshots at 880x560 and 1400x800 generated; 880x560 visually inspected, Mastering Punch selected with bypass preserved. Existing allocation tracking passed; no new audio code. No EBU certification claim.

Reproduce standalone from repository root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/TransientShaperPresetsStandalone.cpp -o /tmp/transient-presets
/tmp/transient-presets
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. tools/reference/TransientShaperPresetsStandalone.cpp -o /tmp/transient-presets-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/transient-presets-san
```
Build full VST3 and tests, run SynthCatTests --fail-on-skip with SYNTHCAT_EBU_TEST_DIR and SYNTHCAT_SCREENSHOT_DIR under Xvfb. Next 7.2f: integrated cost of transient DSP/history and editor, longer representative synthetic signals, paired performance, musical evaluation and native Windows/DAW validation. No Actions dispatch, version change, PR, release or main merge. Single [skip ci] commit on feature/phase-7.
