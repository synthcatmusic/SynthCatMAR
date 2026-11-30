# Phase 7.1e3 — compressor host registration candidate

Base 5d06a09. Integration source and regression tests on feature/phase-7 only. Version remains 0.6.0; no PR, no merge, no remote CI. Single [skip ci] commit to respect owner's quota. Local container has GCC but not JUCE 8.0.8; host integration not compiled or executed here. Previous standalone evidence is not evidence for the registered plugin.

Default signal chain: input_gain -> saturation -> compressor -> output_gain -> limiter -> POST meters -> temporary monitor. Compressor is a free reorderable module, default warm-bypassed using the existing chain's latency-aligned transition. Added latency 0; intended total unchanged 1416+round(.020*Fs) at supported rates. The adapter owns no heap buffers and reads APVTS atomics at segment boundaries; changes to nine controls use the existing 20 ms ramps. Not sample-accurate host automation or coherent multi-parameter transactions. RMS power time constant fixed 30 ms; no external sidechain input, GUI or gain-reduction telemetry in this increment.

Ten appended parameter IDs, version hint 5:
- compressor_bypass: bool, default true
- compressor_threshold: -80..0 dBFS, step 0.1, default -18
- compressor_ratio: 1..40 :1, step 0.01, default 2
- compressor_knee: 0..24 dB, step 0.1, default 6
- compressor_attack: 0.01..1000 ms, step 0.01, default 10
- compressor_release: 1..5000 ms, step 1, default 100
- compressor_makeup: -24..24 dB, step 0.1, default 0
- compressor_mix: 0..100 %, step 0.1, default 100
- compressor_stereo_link: 0..100 %, step 0.1, default 100
- compressor_detector: Peak/RMS choice, default Peak

No previous ID, parameter version hint, format version or plugin identifier changed. Missing PARAM nodes are supplied with denormalised defaults before APVTS replaceState (rather than querying the incoming tree after APVTS may populate it); the existing chain repair appends missing free modules and preserves existing relative order and limiter final anchor. Old project loads should leave compressor bypassed. Test changes extend exact frozen parameter/chain expectations to account for the new module, without relaxing old tolerances.

New JUCE tests: aligned default bypass, analytic linked DC compression, dry mix and global bypass, old-state load on enabled instance, state/order round-trip, mono/stereo active automation and scoped allocation counters. Existing full CI plus standalone references still required, including Linux/Windows compilation, Debug CRT and host smoke. No measured realtime performance claim, no certification, no public release. Next: review compile/test results; GUI and real gain reduction telemetry, then transient shaper. Sidechain remains open Phase 7 scope.
