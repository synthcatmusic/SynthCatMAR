# Development roadmap

Current main: v0.4.0 at 40af0fe (PR #2 merged after owner approval). Phase 5 development is on feature/phase-5. Development is incremental; a phase is complete only after implementation, review and appropriate tests. Later scope is planned, not a claim of implementation.

| Phase | Scope | Current status |
|---|---|---|
| 1 | JUCE/CMake/VST3 skeleton | Consolidated |
| 2 | Modular DSP routing, gain, bypass, state, latency | Consolidated |
| 3 | Loudness, LRA, RMS, peaks, clipping, history | Consolidated with documented limitations |
| 4 | Spectrum FFT and stereo analysis | Consolidated v0.4.0; Builds #25/#26 passed |
| 5 | Four saturation models and oversampling | v0.5.0 candidate; Builds #44–#46 and audit passed, versioned CI and merge approval pending |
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

## Phase 5 (v0.5.0 integration candidate; bypassed by default)
1. Four distinct analog-inspired mathematical models: Tube, Tape, Transformer and Clean; standalone implementation and local validation complete; Build #29 passed. See [SATURATION.md](SATURATION.md).
2. Oversampling x2/x4/x8; standalone FIR core and selected alias/response tests complete; Build #30 passed. See [SATURATION_OVERSAMPLING.md](SATURATION_OVERSAMPLING.md).
3. Drive, mix, character, harmonic intensity and output controls; standalone smoothing and transfer semantics implemented; Build #31 passed. See [SATURATION_CONTROLS.md](SATURATION_CONTROLS.md).
4. DC management and documented gain compensation; standalone primitives and tests implemented; Build #32 passed. See [SATURATION_COMPENSATION.md](SATURATION_COMPENSATION.md).
5. Integrate with stable IDs, bypass, latency and dry/wet alignment; 5.5a composite engine implemented; 5.5b host registration and latency-aware regression updates; Builds #33/#34 passed and owner reported successful FL Studio smoke use. See [SATURATION_ENGINE.md](SATURATION_ENGINE.md). No hidden gain or clipping guarantees.
6. Saturation view with nine real APVTS controls including Auto Gain and static target transfer/harmonic preview implemented; Build #35 passed; owner screenshot confirms panel in FL Studio.
7. Independent DSP reference, block/rate/allocation tests, listening and host checks; v0.5.0 only after review. True Peak limitations remain a prerequisite for Phase 6 ceiling claims.

Phase 5 closeout: independent audit and standalone sanitizer suites passed; owner reported successful FL Studio operation/export. See [PHASE_5_RELEASE.md](PHASE_5_RELEASE.md). Versioned CI and explicit approval are required before merge. Phase 6 starts from the actual approved merge commit.
