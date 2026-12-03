# FineQ Preview consolidation candidate

Base a99b87d (8.11d-perf2d). Local audit: 28/28 headless tests passed in the prior Release run, including spectral continuity, independent numerical references, allocation stress, factory presets and host controller tests. Native JUCE 8.0.8 source is absent locally; codeload.github.com resolution failed again. Reviewed inspector API against JUCE 8.0.8 Component header: tooltip setter belongs to the concrete slider, not Component. Fixed the range tooltip call through a checked Slider cast. Native compilation and execution remain the gate.

Request exactly the existing focused Windows Release push path with [fineq-preview]; no workflow changes, no manual dispatch (which would run extra jobs). Preserve version 0.7.1, factory identity, parameter IDs, main, and existing full Release test gates. Official EBU corpus may remain explicitly skipped under the existing missing-corpus rule. This is a private preview candidate, not an approved release. Do not claim successful VST3 generation until the run and artifact are verified.

## DAW acceptance checklist after successful native build

- New instance with Preset-ready reserve; verify local EQ bypass, input/output levels and PDC.
- Alt+Shift+click on empty graph, select Spectral, use a Bell or shelf, test with a resonant signal; verify orange requested/active indication and combined attenuation overlay.
- Compare neutral gain frequency/Q edits, negative range, attack/release; listen for discontinuities, verify that the host latency remains unchanged.
- Verify multiselection, rectangle selection, wheel Q/range, group drag, zoom/pan, resizing.
- Load legacy spectral factory recipes, save/reload v1 and v2 EQ presets and a DAW project; retain all legacy region settings.
- Verify moderate-load performance in FL Studio first, then test extreme loads separately. Structural transitions can exceed deadlines at high sample rates; realtime qualification remains open.
- No main merge or release without explicit approval.
