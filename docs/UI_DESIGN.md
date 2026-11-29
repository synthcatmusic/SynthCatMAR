# UI direction

Keep the existing dark SynthCat interface usable during DSP development. The Phase 4 editor retains the existing visual identity; full redesign remains Phase 10. New views must be readable, responsive and avoid excessive CPU use. Clearly label units, scales, channel selections, invalid data and stale snapshots. Preserve existing controls and minimum window behavior.

Phase 10 target: professional premium Frutiger Aero, glass-like panels, subtle cyan/blue gradients, tasteful gloss, clear typography, high contrast and restrained animation. Maintain the official SynthCat logo. Avoid decoration that impairs reading precise meters. Support scalable layouts and accessibility, especially keyboard focus and readable controls. Meter rendering is never part of the audio callback.

## Current Phase 4 layout
Gain controls and level meters at left; loudness or spectrum/stereo panel at right. FFT/window/source selectors, smoothing, peak hold, NO BIN indication and scope zoom/trails appear in their relevant views. Footer contains latency, temporary monitor warning/selector and panel toggle. Header shows version and Git revision. Minimum editor 880 x 560. Keep units and measurement/monitor distinction visible; no UI claim that real-time exports are automatically guarded. Windows CI renders are smoke evidence, not exhaustive visual/accessibility testing.
