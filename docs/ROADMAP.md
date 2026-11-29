# Development roadmap

Baseline: v0.3.0 merged into main at ba4bfa7. Development is incremental; a phase is complete only after implementation, review and appropriate tests. Later scope is planned, not a claim of implementation.

| Phase | Scope | Status at start of Phase 4 |
|---|---|---|
| 1 | JUCE/CMake/VST3 skeleton | Consolidated |
| 2 | Modular DSP routing, gain, bypass, state, latency | Consolidated |
| 3 | Loudness, LRA, RMS, peaks, clipping, history | Consolidated with documented limitations |
| 4 | Spectrum FFT and stereo analysis | In progress |
| 5 | Four saturation models and oversampling | Planned |
| 6 | Lookahead true-peak limiter | Planned |
| 7 | Compressor, transient shaper, three-band dynamics | Planned |
| 8 | Eight-band dynamic parametric EQ | Planned |
| 9 | Reference playback, A/B, delta | Planned |
| 10 | Premium Frutiger Aero UI and runtime localization | Planned |
| 11 | Presets and analysis-only mastering assistant | Planned |
| 12 | Validation, optimization and release readiness | Planned |

## Phase 4 delivery sequence
1. Independent FFT and stereo measurement core, calibration tests.
2. Bounded pre/post audio transport, continuous frame assembly, worker ownership and lifecycle.
3. Spectrum display, logarithmic frequency axis 20 Hz–20 kHz (limited by Nyquist), FFT size selection 1024–32768, windowing, smoothing/averaging and peak hold.
4. Stereo L/R spectrum, vectorscope, correlation, width, balance and explicitly routed mid/side monitoring. Read-only default; monitoring must be explicit and reversible.
5. Concurrency/allocation/host validation, documentation and owner review. Bump to v0.4.0 only after integration.
