# Composite saturation engine — Phase 5.5a

The standalone engine composes the prior four increments. It is not registered in ModuleChain or exposed in the VST3 yet. No existing host parameter IDs, state, active latency, plugin version, or GUI changes. Phase 5.5 is split because the existing processor tests intentionally require zero latency and exact untouched sample positions; those contracts must be updated explicitly, not silently weakened.

## Signal path
Dry path: fixed 112-sample delay, preserving finite float samples. Wet path: selected x2/x4/x8 FIR interpolation -> controlled waveshaping (drive, character, intensity and weighted model morph) -> FIR decimation -> pad to 112 samples (48/16/0 samples respectively) -> 2 Hz DC blocker -> optional shared precomputed reference gain. Mix and output gain are applied to aligned paths, then a 20 ms enable crossfade to/from dry. Bypass defaults to disabled saturation (delayed dry). FIR integer group delays align nominally, but the IIR changes low-frequency phase; null cancellation of active wet is not guaranteed. Mix zero with unity output and settled enable preserves aligned dry. The IIR tail persists.

Advance controls once per base-rate sample frame, shared across mono/stereo; the same frame is held for all high-rate evaluations during that base frame. Drive/character/intensity and model operate at the high-rate nonlinear stage; mix and output apply at the output frame. This is not sample-accurate delayed automation alignment. Model selection transitions via a convex weighted sum of four controlled models over 20 ms, retargeting from current weights. Enable also ramps over 20 ms. Reference gain ramps over 50 ms; default unity. No off-thread calibration scheduling is implemented; caller supplies a precomputed scalar. Fixed factor chosen in prepare, changing it live is not implemented. Both channels keep independent audio state. All factors have preallocated storage but only one factor runs. Warm bypass still processes the wet path; CPU cost needs profiling. No allocations or locks in streaming source. Must prepare before use and keep channel topology fixed until reprepare. Wet input bounded; invalid audio sanitized; no clipping or peak guarantee.

## Local validation

GCC 14.2.0 optimized C++17 -Werror: 36 checks, zero failures. ASan/UBSan: 36 checks, zero failures. Prior oversampling suite rerun against the extended header: 70 checks, zero failures. New tests: all factors at 48 kHz, aligned bypass and mix-zero bit equality, mono/stereo and block partition equivalence, shared control timing, retarget, finite invalid-sample recovery, active audio modification, no leakage, six base rates for DC rejection with x2. Allocation tracking case registered for JUCE, not run locally. No full plugin compilation, host tests, full rate/factor matrix, measured deadline or audible-click guarantee. At start Builds #31 and #32 were still running; Build #30 passed.

    g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_ENGINE_STANDALONE Source/Tests/SaturationEngineTests.cpp -o engine-test
    ./engine-test
    g++ -std=c++17 -O1 -g -fsanitize=address,undefined -DSYNTHCAT_ENGINE_STANDALONE Source/Tests/SaturationEngineTests.cpp -o engine-san
    ./engine-san

Local tested hashes: engine dc6504810b33b47c628670cf94ce2c885821f012; oversampling 9b5249bb994751c0c83b05aadc137ef2e1d9278a; tests 6beee26a1e88615a1cf9ae725dbf8ae7b5e9e9d9.

## Phase 5.5b gate

Register ProcessingModule with fixed latency and stable APVTS IDs/default disabled, choose documented factor-switch policy, implement state migration and reset, decide reference compensation transport and scheduling, report latency and tail, update regression expectations to compare aligned samples without relaxing exact bypass assertions, run full Windows CI and DAW validation. The plugin remains at v0.4.0 behavior until that registration. Keep main unchanged.

Phase 5.5b registers a host-facing module with fixed latency and APVTS parameters. See [SATURATION_HOST.md](SATURATION_HOST.md) for the candidate and outstanding validation. Earlier standalone-only statements describe 5.5a.
