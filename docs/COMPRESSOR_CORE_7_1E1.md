# Phase 7.1e1 — optimization and dynamics automation

Base db0d87b, version stays 0.6.0. Quota-saving commit [skip ci]; no host registration or parameter IDs yet. Preserve previous DSP endpoints. Separate the envelope update from linear gain conversion, share two log conversions per stereo detector across its three lanes, share prepared curve coefficients. No approximation to log/pow. Six previously discarded pow calls are removed from the source path; compiler may already have elided them. No speedup claim: exploratory local alternating runs (2M stereo frames at 48k, fixed settings, GCC -O3) old 214–245 ms, new 214–245 ms, overlapping timings. Not a host benchmark.

Threshold and knee ramp in dB; ratio ramps via gain-curve slope 1/R-1; attack and release interpolate their one-pole coefficients (not milliseconds). All five use 20 ms sample-indexed ramps; endpoints are exact prepared coefficients. RMS window remains prepare-only. Updates must be on processing owner; no concurrent API. setCurve accepts prepared/interpolated finite coefficients only. No added latency. Prior four mix/control ramps are unchanged. Repeated identical targets don't restart a ramp; changed fields retarget individually. No allocations introduced by design, but allocation instrumentation and actual host/CPU profiling remain pending.

Local GCC 14.2 C++17 -O2 strict warnings and separate ASan/UBSan -O1 -g -no-pie, UBSAN_OPTIONS=halt_on_error=1:
- scalar standalone 14474502 checks
- stereo standalone 589854 checks
- mix standalone 476000 checks
- new automation oracle 384008 checks (8 rates, 192000 frames, asymmetric random stereo, independent output-curve and envelope recurrence, simultaneous curve/mix/link/mode changes, mid-ramp retarget, repeated target, reset)
- independent Python scalar reference 216270 comparisons, max absolute error 1.15e-13
Total 16140634 checks/comparisons per pass, all passed, no sanitizer diagnostics. Tolerance for new float output oracle 2e-6 absolute. Counts are assertions/comparisons, not independent scenarios. Local sources verified by Git blob hashes before upload. CI prepared, not executed. No JUCE/VST3 or thread-safety claim.

Next 7.1e2: bounded mono/stereo block adapter, allocation tests and host contract; then APVTS registration with stable IDs, default warm bypass, zero added PDC and old-state repair, full CI before marking integration validated. Existing phase-6 and 7.1 debt remains.
