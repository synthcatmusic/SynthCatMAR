# FineQ extraction and MAR follow-up plan

## Shared core

Pin standalone development to the exact validated MAR source commit `32e771dfab482b72e8aaaeb175532cba795f770e` (Build #86). Keep a single authoritative implementation of DSP, factory recipes and reusable EQ models; do not rewrite the algorithms or copy the 212 presets into divergent catalogues. A pinned submodule is acceptable during the extraction. Formalize a small processor/panel host interface and stable shared-core contract before independent releases; generated source adapters are transitional and must fail closed on upstream mismatch.

Standalone FineQ must have its own VST3 identity, host state root, processor/editor, EQ-only parameter layout, sidechain and latency policy. Do not alter MAR's existing VST3 identifiers or accidentally register other mastering modules. Audit preset format compatibility separately from host session compatibility. Start with mono/stereo; no surround promise. Verify actual binary identity, host scanning, latency and isolation, neutral/bypass null, filter/dynamic/spectral responses, all presets, state round trip, automation gestures, undo, Match/Auto Gain, window reopen, resizing and UI at supported DPI. Run core reference tests and native processor/editor tests in Windows Release before DAW checks; use focused CI to conserve minutes. Review JUCE and all distribution licenses before any public binary release.

## MAR: resume development in separate increments

1. Preserve Build #86 as a rollback/reference point. A documentation-only checkpoint is not a new binary.
2. Finish Phase 8 gates and decide scope of 8.13 (instance manager) and 8.14 (audit) explicitly; no silent declaration that Phase 8 is complete.
3. Next module modernization: audit the existing stereo compressor first (detector sources, gain reduction, transfer display, presets, automation, latency and CPU). Compare measured behavior with its original references; propose UI and DSP changes separately. Do not change working algorithms solely for visual parity.
4. Then review multiband crossover/phase policy and per-band visualization, saturation (harmonic response, aliasing, gain compensation, oversampling transitions) and limiter (guard, reconstruction, history and output ceiling) in independent, reversible increments. Retain prior test gates and stable parameter IDs.
5. Keep Phase 9 reference/A-B/delta, localization and other roadmap work distinct from DSP refactors. Record exact build commits, tests, known limitations and owner acceptance before any main merge.

No new production code, release or workflow changes in this planning record.
