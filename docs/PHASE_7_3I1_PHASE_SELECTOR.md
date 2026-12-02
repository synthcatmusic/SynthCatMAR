# Phase 7.3i1 — deferred phase selector

Local experimental candidate. Based on 7.3h4; its lazy rendering changes remain experimental (h4 whole-editor benchmark did not demonstrate an improvement over h3). No remote writes or GitHub Actions. Apply exactly one patch: incremental against 7.3h4 or cumulative against f9d94470ef1054eaa691859b58d8b327da8c0dd0. The overlay contains changed source files, not a full checkout. The default CMake mode remains OFF. Existing fixed IIR and FIR factory variants are retained; all variants use the same plugin identity, so do not install them simultaneously.

## Policy

- New opt-in `SYNTHCAT_EXPERIMENTAL_MULTIBAND=SELECTABLE` has 73 parameters (35 previous + 38 multiband). `multiband_phase_mode` (version hint 7, choice 0 Minimum Phase / 1 Linear Phase) is persisted in APVTS and declared non-automatable. Existing OFF / IIR / FIR layouts remain 35 / 72 / 70 parameters. Choice and both cutoff parameters are always present in SELECTABLE, and never registered/unregistered during streaming.
- The phase choice is latched exclusively at module prepare. It is not read during audio processing or reset. Host preparation must follow JUCE's quiescent lifecycle (no concurrent processBlock or reset). Chain rebuilds module/global delay lines and calls setLatencySamples with the total latency. Choice updates during processing change only the requested value, including any subsequently saved state. No forced stop, suspension, host restart or latency change from the audio thread. Stop alone need not cause prepare; save/reopen the project or reactivate through the host, checking the active status. No claim of seamless live switching.
- IIR cutoffs are live when IIR is active; FIR remains fixed at 180 / 2500 Hz, and the stored IIR targets are retained. The UI disables cutoff controls when the FIR is active, shows pending reprepare if requested != active, and displays not prepared when the processor stream is inactive. The phase indicator uses a lock-free atomic publication; the footer uses a single packed uint64 publication of samples and rounded hundredths of milliseconds, not a direct concurrent read of JUCE's mutable latency field.
- Legacy projects missing the new parameter default to IIR; an old fixed-FIR experimental state did not store its phase mode, so it cannot be distinguished reliably from an IIR state solely by the missing selector; explicitly choose FIR after importing it. Earlier standard projects restore multiband bypass. State restore while prepared updates the request, not the running mode.
- Existing IIR bypass phase interference, FIR fixed cutoffs, possible FIR pre-ringing and other h4 limitations remain. No host PDC verification, native UI test, Windows build or new performance benchmark/sanitizer run in this increment.

## Reproduction

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSYNTHCAT_JUCE_DIR=/path/to/JUCE -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=SELECTABLE
cmake --build build --target SynthCatTests SynthCatMasteringToolkit_VST3 --parallel 3
SYNTHCAT_EBU_TEST_DIR=/path/to/ebu-wavs SYNTHCAT_SCREENSHOT_DIR=/path/to/screenshots xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
```

Tests compare selectable vs fixed mode audio exactly during pending requests, prepare transitions in both directions, state round-trip and legacy default restoration, 6 sample rates x mono/stereo, allocation tracking where available, APVTS/GUI bidirectionality, disabled IIR cutoffs in FIR, active/pending status and bounds at two window sizes. Screenshots are software-rendered editor snapshots, not a DAW session. The first run was passing; inspection of the first snapshot showed the footer had not yet refreshed after preparation. The final candidate explicitly refreshes the footer from its atomic publication and adds checks of the samples/milliseconds before and after the switch. See logs for actual results.

## Final measured results

Linux Release / JUCE 8.0.8, SELECTABLE: build and VST3 link exit 0. First suite: 159 subtests, 27,406 passed, zero failed/skipped. Final suite (atomic footer update and explicit display checks): 159 subtests, 27,480 passed, zero failed/skipped. Selectable processor subtest: 396 checks; selectable editor subtest: 97 checks, including screenshot output. Official EBU: 64/64 WAVs, 118 comparisons, zero numerical failures, missing or invalid files. Both final patches apply to their local verified baselines and reproduce all overlay files byte-for-byte. The existing compiler warnings remain. The VST3 build metadata remains v0.6.0; this is not a v0.7.0 release.
