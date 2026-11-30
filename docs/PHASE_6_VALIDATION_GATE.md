# Phase 6.7a — pre-CI validation gate (2026-11-30)

Base feature/phase-6 commit e941fdf868b6e71f7c82bee03aaaf63aadba5058; main 71e3bef65cb99b8be83778877ca65c236117c62a. Last completed focused Windows and Linux runs are for c33ca66, not this candidate. No Actions dispatch in this increment. Current allowance not directly verified; monthly quota is a concern. Connected GitHub operations expose no new workflow dispatch action, so the owner can initiate via Run workflow. Do not rerun an older SHA and count it as current validation.

## Fresh local regression

Existing local source copies were hash-checked against the current Git tree. Recompiled GCC 14.2.0, C++17, -O3 -Wall -Wextra -Wpedantic -Werror (thread test with -pthread).

| Suite | Checks | Failures |
|---|---:|---:|
| LookaheadGainStandalone | 471655 | 0 |
| LimiterHistoryStandalone | 2654227 | 0 |
| LimiterGainEnvelopeStandalone | 1463706 | 0 |
| CombinedLimiterAuditStandalone | 3148512 | 0 |
| GuardedLimiterEngineStandalone | 3257168 | 0 |
| LimiterHistoryPlotStandalone | 6806 | 0 |
| LimiterPresetsStandalone | 223 | 0 |

Combined audit: 36 configurations, 294948 frames; max grid ratio 0.999990011534902 (excess -8.67591387931351e-05 dB relative to internal target), max audio gain alignment error 2.36668067643553e-08, max direct detector difference 4.44089209850063e-16. Fixed regression max gain error 2.2204460492503131e-16, max audio error 0, max FIR excess -8.6621252084998718e-05 dB. No new sanitizer run in this increment; prior sanitizer evidence is separately documented. Concurrency count varies. No DSP changes here. This is not continuous reconstruction certification, nor whole-plugin/GUI validation.

## Static review and corrections

- Timer-based preset reflection could overwrite the selection before ComboBox asynchronous onChange. Guard against overwriting a selected ID different from the last reflected value, force reflection after explicit preset application. New deterministic editor test simulates the pending notification interval. No parameter IDs or DSP changes. Actual JUCE notification behavior still to be tested.
- Focused Windows host workflow did not set screenshot directory unlike the full build workflow. It now saves editor screenshot artifacts even if tests fail, retaining nonzero test exit status. Existing test failure/skip policy unchanged. No trigger change.
- Enable label hover for history legend and master peak tooltip.

## Release gate (not yet passed)

1. On the exact same candidate branch SHA, manually run True Peak detector audit and require all existing independent references and sanitizer steps green. Check detailed logs and measured performance, not merely workflow badge.
2. Run Limiter host adapter audit on that SHA after Linux succeeds. Require JUCE Release tests, screenshot review at min/default/large sizes, candidate VST3 artifact and revision match. If failure, fix on feature/phase-6 and repeat relevant gates.
3. DAW tests: FL Studio primary (then REAPER/Ableton where possible), bypass and trim routing, fixed latency/PDC, actual limiter effect, presets and host automation, graph/freeze/resizing, output meter, export and CPU at supported rates. In particular at 48k PDC 2376 samples; true-peak hold is the existing meter, not a reconstruction certificate. Monitor at safe level, avoid claiming codec compliance.
4. Debug CRT and full integration build; distinguish unavailable external EBU corpus from failure. Full PR build runs on PR and may consume Windows minutes, so do not open PR merely to run tests while quota uncertain.
5. Version 0.6.0 and release notes only when ready for validation; repeat relevant checks at versioned SHA, PR for owner review. No merge or release publication without authorization. Current version remains 0.5.0. No new compile of JUCE in local container, dependencies unavailable.

Existing docs and test tolerances retained.

## Windows audit #3 and corrective increment

Run 46483727286, job 142077595074, candidate 6c34d80: configure and JUCE test compilation pass. 132 tests, 22187 checks passed, 2 failed, 1 allowed external EBU skip. VST3 generation correctly skipped. Screenshot artifact 15409980312 retained. Actual live screenshot inspected: ceiling is visible but antialiased (252 pixels RGB 202,101,117 in graph crop; zero exact intended colour). Fix to integer-aligned ceiling band >=2 px, keep existing pixel test and add independent real history ceiling assertions. Release failure arises from continuous skewed NormalisableRange mapping before quantization; JUCE 8.0.8 RangedAudioParameter converts then snaps. Local C++ arithmetic replica reproduces 149.999984741 ms, snapped exactly 150; all 1996 legal values round-trip exactly. Correct test contract rather than weaken tolerance or change mapping. All other parameter assertions unchanged; assert actual APVTS default, step, skew and full legal release grid. Full JUCE rerun required; no release claim. No new Actions run requested, Windows still manual.

## Windows audit #4 and APVTS lifecycle correction

Run 46495730779 at 37d0a34, job 142120020757: compile passes, 132 tests, 24189 checks passed, one failed, one allowed EBU skip; VST3 skipped. Ceiling regression passes (14 checks), all 99 preset checks pass, and 1996 legal release round trips pass. Only exact initial raw APVTS default assertion failed. JUCE 8.0.8 source (modules/juce_audio_processors/utilities/juce_AudioProcessorValueTreeState.cpp, ParameterAdapter constructor) intentionally does not snap its initial raw value for legacy reasons; parameterValueChanged denormalises via snapped parameter conversion. Raw Windows value was printed rounded to 150 in logs, not measured at full precision. New test requires finite raw exactly matching either unsnapped mapping or legal default, bounds round-off independently to 4*float epsilon*150, asserts snapped value exactly 150, verifies exact APVTS notification at 151 and restored 150, logs nine decimal places on failure. No runtime parameter change or relaxed legal default/grid assertions. Candidate audit #5 pending. Owner approved another Windows compilation. No main modifications.
