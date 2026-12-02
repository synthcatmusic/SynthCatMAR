# Phase 7.2a — standalone transient shaper core

Base 9ef3ead0d78f4cd38f1db48c1edb0ffe9a75d15a. Initial original candidate design; no external proprietary algorithm or preset claims. Standalone C++17 single-owner stereo-frame core only. No plugin registration, host parameters, GUI, routing, sidechain, state, bypass or version changes in this increment. Existing production audio path remains untouched.

## Mathematical specification

Sanitize each nonfinite input to zero; common detector x = max(abs(L), abs(R)). Three asymmetric peak envelope followers: F (1 ms rise, 20 ms fall), A (30 ms rise, 20 ms fall), S (1 ms rise, 150 ms fall). Each follows e += (1-exp(-1/(Fs*tau)))*(x-e), choosing rise when x>e. Time constants are 63.2% step-response constants. Prepare precomputes coefficients using expm1. Envelope values below 1e-30 are cleared. Onset = max(0,F-A)/(F+1e-5), tail = max(0,S-F)/(S+1e-5). Both are bounded to [0,1], with a regularizing floor near -100 dBFS; approximately level-independent well above the floor, not strictly level-independent. Tail control acts on decays, not indefinite steady-state gain.

Attack and Sustain amounts each -12..+12 dB (nonfinite -> 0), linear 20 ms ramps, repeated identical targets do not restart ramps. Target dB = clamp(attack*onset+sustain*tail,-24,+24). Applied dB follows this with a 1 ms one-pole smoother, snaps to zero below 1e-12 dB. Apply same 10^(dB/20) amplitude factor to L/R, clamp extreme output to finite float range. Finite samples returned bitwise unchanged when applied dB is zero; default neutral after prepare/reset. Mono can be represented by duplicating the input, wrapper pending. Zero algorithmic delay/lookahead, causal detector cannot predict the first onset sample; no guarantee of clip prevention or true-peak ceiling. Positive amounts can increase peaks above full scale. Reset clears envelopes/gain and snaps settings to current targets, prepare clamps finite Fs to 8..384 kHz or uses 48 kHz on nonfinite input. No dynamic storage, explicit locks or I/O in core; allocation instrumentation and callback performance still pending, not a hard realtime guarantee.

## Offline verification

GCC 14.2.0 Debian C++17 -O2 strict warnings; 3,684,812 checks passed (eight rates from 8 to 384 kHz, neutral bitwise, sign/response to step and decay, symmetric controls, linked output, nonfinite/extreme/denormal, reset). Separate -O1 -g ASan/UBSan no-pie with halt_on_error: same 3,684,812 checks, no diagnostics. Independent Python recurrence with exp and closed-form ramp interpolation: 196,608 comparisons over 24,576 stereo frames, six host rates, fixture levels and automation; max envelope absolute error 4.26325641456e-14, max gain dB error 8.18345391451e-13, both output channels identical numerically after float32 rounding on this fixture. Tests are synthetic, not listening evaluation or whole plugin regression; no musical corpus, performance, native DAW or Windows validation yet. Existing 7.1g4 EBU result belongs to unchanged production code, not a new suite execution. All three source blobs match local tested files.

Reproduce from repository root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/TransientShaperStandalone.cpp -o /tmp/transient-tests
/tmp/transient-tests
python3 tools/reference/transient_shaper_check.py /tmp/transient-tests
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. tools/reference/TransientShaperStandalone.cpp -o /tmp/transient-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/transient-san
```

Next 7.2b: block adapter, mono/stereo, variable partitions, automation and allocation/performance tests; then module registration, wet/dry, bypass/state/telemetry, GUI, strict full-plugin regression and host validation. Fixed envelope constants and linked detector are deliberate first-increment choices, subject to musical evaluation. No Actions dispatch, PR, merge, or release. Single [skip ci] commit on feature/phase-7.
