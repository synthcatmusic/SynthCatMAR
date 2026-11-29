# Phase 5 audit — first hardening increment

Baseline: 145fd7742ff4, Build #35 successful. Owner screenshot in FL Studio shows the saturation editor and 112-sample host latency. This is a visual/owner smoke check, not an exhaustive listening or host audit.

Review: all four curves, fixed-factor FIR, controls, DC/compensation, composite engine, APVTS adapter, editor and existing tests inspected. Verified source-level issues:
- Requested factor may differ from actual prepared factor. Publish selected factor via processor-owned lock-free atomic, clear on release; editor labels actual and pending separately. Selection remains prepare-only.
- Harmonic bars lacked numerical axis labels; add 0/-50/-100 dBc. Transfer plot scale includes endpoints to avoid clipping asymmetric Tube curve. Preview remains static.
- Composite output used dry + active*(mixed-dry), losing small fully wet results for extremely large finite dry values. Explicit endpoint and weighted interpolation fix cancellation. Bound final float conversion to representable range, not to full scale. Does not fix upstream/downstream gain overflow or act as limiter.

Validation added: 72 combinations (six base rates, three factors, four models), finite output, partition equality and silent other channel; extreme finite two regressions; prepared factor vs changed request and release lifecycle; editor factor status. New tests not yet run locally, CI pending. Existing Build #35 does not validate these changes.

Release gates still open: new CI, DAW checks including factor reprepare and automation, reference compensation integration or explicit scope deferral, live switching policy, CPU profiling particularly warm bypass and x8/192 kHz, rate/frequency/amplitude alias matrix, state and tail tests. No v0.5.0 release or merge. Preserve main.

## Owner feedback: lag while turning saturation knobs
Source confirms the previous refresh was driven by the editor's 4 Hz timer (250 ms nominal interval). Dedicated nominal 60 Hz preview scheduling (about 16-17 ms), cached DFT basis and transfer points, plot-only invalidation and hidden-tab stop/hidden-editor guard implemented. Existing audio smoothing remains 20 ms; not an audio-latency fix. Offscreen tests check timer interval and lifecycle, not wall-clock GUI responsiveness. CI and FL Studio retest pending.
