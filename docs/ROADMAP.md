# Development roadmap

Current main: v0.3.0 at ba4bfa7. Phase 4 version candidate: v0.4.0 on feature/phase-4, awaiting its own CI and owner-approved merge. Development is incremental; a phase is complete only after implementation, review and appropriate tests. Later scope is planned, not a claim of implementation.

| Phase | Scope | Status at Phase 4 review |
|---|---|---|
| 1 | JUCE/CMake/VST3 skeleton | Consolidated |
| 2 | Modular DSP routing, gain, bypass, state, latency | Consolidated |
| 3 | Loudness, LRA, RMS, peaks, clipping, history | Consolidated with documented limitations |
| 4 | Spectrum FFT and stereo analysis | Implemented, Build #24 audited; v0.4.0 review pending |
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
5. Concurrency/allocation/host validation, documentation and owner review. Version candidate prepared after Build #24; merge only with owner approval and candidate CI.

## Next: Phase 5 (planned, not implemented)
1. Four distinct analog-inspired mathematical models: Tube, Tape, Transformer and Clean; characterize transfer, harmonics and DC.
2. Oversampling x2/x4/x8; evaluate aliasing and filter response.
3. Drive, mix, character, harmonic intensity and output controls; smooth parameter changes.
4. DC management and documented gain compensation.
5. Integrate with stable IDs, bypass, latency and dry/wet alignment; no hidden gain or clipping guarantees.
6. Usable controls and harmonic visualization.
7. Independent DSP reference, block/rate/allocation tests, listening and host checks; v0.5.0 only after review. True Peak limitations remain a prerequisite for Phase 6 ceiling claims.
