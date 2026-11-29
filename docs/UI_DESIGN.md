# UI direction

Keep the existing dark SynthCat interface usable during DSP development. The Phase 4 editor retains the existing visual identity; full redesign remains Phase 10. New views must be readable, responsive and avoid excessive CPU use. Clearly label units, scales, channel selections, invalid data and stale snapshots. Preserve existing controls and minimum window behavior.

Phase 10 target: professional premium Frutiger Aero, glass-like panels, subtle cyan/blue gradients, tasteful gloss, clear typography, high contrast and restrained animation. Maintain the official SynthCat logo. Avoid decoration that impairs reading precise meters. Support scalable layouts and accessibility, especially keyboard focus and readable controls. Meter rendering is never part of the audio callback.

## Current Phase 4 layout
Gain controls and level meters at left; loudness or spectrum/stereo panel at right. FFT/window/source selectors, smoothing, peak hold, NO BIN indication and scope zoom/trails appear in their relevant views. Footer contains latency, temporary monitor warning/selector and panel toggle. Header shows version and Git revision. Minimum editor 880 x 560. Keep units and measurement/monitor distinction visible; no UI claim that real-time exports are automatically guarded. Windows CI renders are smoke evidence, not exhaustive visual/accessibility testing.

## Phase 5.6 saturation view (candidate)
The footer SATURATION button opens a third view in the existing right panel; RETURN restores the previously selected loudness/analysis view. It is not persisted as a separate view. All eight saturation controls attach to existing APVTS IDs; reset defaults are read from the parameters. Oversampling is explicitly marked NEXT PREPARE. The transfer and H1-H9 harmonic preview (dBc, 0 to -100 display range, reference sine peak 0.5) is a static target calculation on the message thread, not live metering; it excludes filter/DC/oversampling/transitions and reflects settings even in bypass. Auto gain is not yet exposed. Existing dark/cyan theme and 880x560 minimum preserved. Offscreen render/control checks added; CI and actual visual review pending.

Phase 5.7 audit increment: factor label distinguishes actual prepared factor from next requested setting, via lock-free mailbox; harmonic graph has 0/-50/-100 dBc ticks and transfer scales to its endpoints. No new parameter IDs or live factor switch.

Phase 5.7 responsiveness fix: the saturation preview uses a dedicated nominal 60 Hz message-thread timer, rather than the editor's 4 Hz status timer. Stop when the tab is hidden; skip preview work when the host hides the editor. Recompute only changed target snapshots, reuse immutable 256-sample H1-H9 DFT basis and cache 193 transfer points, invalidate plot bounds only. Same reference calculation, no DSP/latency change. JUCE timer/paint delivery is best-effort, not a measured frame-rate guarantee.

Current v0.5.0 saturation view: nine APVTS controls, Auto Gain toggle, active/target factor label with live factor changes, static target preview including compensation, nominal 60 Hz refresh while visible. No measured live harmonic plot; full redesign remains Phase 10. Historical 5.6 notes above are superseded.
