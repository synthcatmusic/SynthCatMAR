# Phase 7.3h1 — per-band telemetry

Local experimental candidate, incremental against the exact 7.3g3 overlay, cumulative against the tracked changed-file baseline of f9d9447. No GitHub writes, Actions dispatch or release.

## Contract
- ThreeBandHistory holds 512 completed bins of round(Fs*0.010) samples, 5.12 seconds at the six supported nominal rates. An incomplete bin is not published. Each of three bands reports stereo-max absolute input sample amplitude, stereo-max absolute output sample amplitude (post per-band makeup, mix, solo/mute), and minimum internal linear compressor gain across both channels and the bin. These are sample peaks, not true peaks or RMS. Convert positive amplitude to 20 log10(amplitude); define display floor for zero. Gain reduction is -20 log10(minGain). Silence reports zero amplitude, unity internal gain for neutral dynamics. Gain reduction can remain nonzero in warm bypass or muted bands; global mix and chain bypass do not affect these internal meters. Not actual master-output telemetry.
- Optional history tap in ThreeBandRoutingCore leaves rendering arithmetic unchanged; ThreeBandModule owns the noncopyable fixed ring. Mono duplication follows the DSP core. APIs readMultibandTelemetry and readMultibandHistory on SynthCatProcessor; conventional build returns false. Reset/prepare invalidate existing bins, and processor release gates access. Writer is the processing owner; prepare and reset follow existing owner/lifecycle restrictions. Multiple readers allowed; bounded atomic snapshots, no retry inside the audio callback or reader. Every slot uses sequentially consistent atomic stamp and values, with an epoch around reset/reprepare. A reader must discard output if false. A full history read copies at most 512 bins; latest reads only one bin. An epoch change or slot overwrite can cause a failed read, so UI should retain previous valid frame only when appropriate, never treat a failed read as current. No incremental GUI snapshot cache yet.
- No new APVTS IDs, state migration, mode switch, latency change, GUI panel, host automation, or audible route changes in this increment.

## Observed validation
- C++17 GCC strict warnings/Werror standalone: 180652 checks. Six rates, two routing modes, mono/stereo; sample-level bitwise equivalence with and without history tap; expected per-band peaks/gain for known fixture, ring wrap, partial bin, reset, invalid rate and concurrent readers. ASan+UBSan and TSan separately pass the same standalone matrix. Concurrent reader counts are scheduler-dependent; sequence-coded changing values verified against each published bin. No claim of whole-plugin sanitizer coverage.
- Full Linux Release JUCE suite with original EBU files: 154 tests, 25463 passed checks, 0 failed, 0 skipped; 64/64 WAVs, 118 comparisons, 0 numerical failures, missing or invalid files. Additional tests: warm bypass, lifecycle, both mode constructors, fixed bin timing, nonzero GR, reset and tracked allocation counter. Initial compilation failed because JUCE UnitTest formatting does not accept unsigned int in expectEquals; corrected test comparisons only. Existing warnings remain. Linux VST3 OFF wrapper successfully linked; IIR/FIR processor variants exercised by unit tests, not separately relinked as VST3 wrappers this turn. No actual Windows/DAW/PDC/audio-listening verification. No integrated performance benchmark yet; later measure history copy and graphics overhead. No new binary shipped.

## Reproduction
From repository root, apply ONE patch (incremental on exact 7.3g3 or cumulative on f9d9447). Run:

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/ThreeBandHistoryStandalone.cpp -o /tmp/mbhistory
/tmp/mbhistory
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -pthread -I. tools/reference/ThreeBandHistoryStandalone.cpp -o /tmp/mbhistory-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/mbhistory-san
g++ -std=c++17 -O1 -g -fsanitize=thread -fno-omit-frame-pointer -no-pie -pthread -I. tools/reference/ThreeBandHistoryStandalone.cpp -o /tmp/mbhistory-tsan
TSAN_OPTIONS=halt_on_error=1 /tmp/mbhistory-tsan
cmake --build build --target SynthCatTests SynthCatMasteringToolkit_VST3 --parallel 2
SYNTHCAT_EBU_TEST_DIR=/path/to/ebu-wavs xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
```
