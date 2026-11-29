# Saturation DC management and reference gain compensation — Phase 5.4

Standalone DSP primitives; no routing, plugin latency, host parameter IDs, state, GUI or version changes.

## DC blocker

First-order high-pass, bilinear transform with 2 Hz prewarped cutoff. k=tan(pi*2/fs), b=1/(1+k), a=(1-k)/(1+k), y[n]=b*(x[n]-x[n-1])+a*y[n-1]. One independent state per channel; prepare/reset while quiescent, at actual processing rate. Finite input clamped to +/-64; invalid input mapped to zero, tiny values below 1e-30 flushed. Must call prepare before processing. Valid rate 8 kHz–2 MHz, fallback 48 kHz. No allocation, locks, or unbounded loops in streaming code.

Magnitude is tan(pi*f/fs)/hypot(tan(pi*f/fs),k). Approximate attenuation: 2 Hz -3.0103 dB; 10 Hz -0.1703 dB; 20 Hz -0.04321 dB; 100 Hz -0.00174 dB. The filter is not linear phase: it changes low-frequency phase and can alter transient peaks, has an IIR tail and does not add an explicit sample delay. Integration must consider dry/wet phase, startup, reset, bypass, oversampling and tail handling. DC removal is intended only in the active wet path, not in metering-only operation.

## Optional reference compensation

No dynamic loudness normalizer. Compute a scalar OFF the audio thread for a fixed wet transfer and the chosen drive, intensity and character (before DC filter, mix and output gain). Evaluate 1024 evenly spaced phases of a sine at peak 0.5 (~-6.02 dBFS peak). Dry AC variance is 0.125. Estimate wet AC variance with Welford accumulation, excluding the DC component. Gain=sqrt(0.125/variance), bounded to +/-12 dB. Invalid or effectively DC-only reference returns unity. The exact Phase 5.1 Tube formula at unity drive yields 1.036587321157787 (about +0.31 dB); DC mean -0.03965072793880983 on this fixture. Does not compensate perceived loudness, LUFS, program-dependent gain, the frequency-dependent filters, or clipping. Output can exceed full scale.

SaturationGainCompensation defaults to unity, explicitly enabled by caller, and ramps precomputed positive scalar gains over 50 ms in linear amplitude. Repeated identical targets do not restart ramps; new targets start at current value. Share gain across channels, advance once per frame. Off-thread calibration is not part of callback: safe target publication, automation scheduling and stale-coefficient policy are unresolved integration work. The user must be able to disable compensation. No hidden gain in default measurement mode.

## Validation

GCC 14.2.0, optimized C++17 -Werror: 70 checks, zero failures. ASan/UBSan: 70 checks, zero failures, no diagnostics in this run. Six base rates 44.1/48/88.2/96/176.4/192 kHz; analytic impulse and steady-state magnitude at 2/20/1000 Hz, two-second DC step, invalid values, channel independence, reset, 50 ms ramp endpoints and retargeting, gain limits and independent NumPy Tube calibration (2e-12 tolerance). JUCE allocation case registered but not executed locally. No whole-plugin build, timing/host tests, full oversampled-rate test matrix or integrated compensation behavior validated in this increment.

    python tools/reference/saturation_compensation_reference.py
    g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_COMPENSATION_STANDALONE Source/Tests/SaturationCompensationTests.cpp -o compensation-test
    ./compensation-test
    g++ -std=c++17 -O1 -g -fsanitize=address,undefined -DSYNTHCAT_COMPENSATION_STANDALONE Source/Tests/SaturationCompensationTests.cpp -o compensation-san
    ./compensation-san

Local tested C++ blob hashes: bab0e92090806d9d19fdc52d9775e09d58a48690 (header), 0325fba7da3595a71b35562769eb70e074462a88 (tests).

Next: 5.5 integration, including prior CI review, fixed latency/dry-wet alignment, smooth model and factor switching, and stable host parameter IDs. Keep main unchanged.
