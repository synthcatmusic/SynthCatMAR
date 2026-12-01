# Phase 7.3f6 — bounded cutoff trajectory, research result

Base: supplied Phase 7.3f5 archive. No modification of the previous engines, production processor or repository. New single-producer utility `ThreeBandCutoffTrajectory.h` submits exact intermediate cutoff targets to the existing staggered dynamic FIR. Each accepted step moves each edge by at most 10 Hz, independently, toward the newest requested target. Invalid requests and busy/failed submit calls do not advance the accepted endpoint. The remaining trajectory is replaced on retargeting; already accepted banks cannot be canceled. Endpoints are reached exactly. `lastAccepted()` is the queued endpoint, not the current audible frequency. The utility must be used by a single non-audio producer; it does not make `submit` real-time safe. On quiescent reset, explicitly rebase to the actual surviving endpoint; no automatic reset synchronization is provided. Do not mix direct submissions with the planner while expecting bounded steps.

## Validation

Strict C++17 optimized and ASan/UBSan builds both passed 934,489 checks, maximum absolute sample error 4.4408920985e-16. Fake-engine checks cover a full 650-step two-edge sweep, busy rejection, randomized retargets, exact final targets and invalid values. Real f5 engine tested on six rates and three FFT partition sizes (18 configurations), three queued steps per configuration, independent fixed-bank FFT oracle, nonfinite sample, exact fade timing, unity reconstruction and identical-channel alignment. No new concurrency or allocation claims: planner is a non-audio helper, previous engine unchanged; no TSan rerun this increment.

## Acoustic study

SciPy `firwin` (Blackman, 20 ms half-length) compared linearly blended adjacent banks with independently designed exact intermediate cutoffs on a 32,768-point FFT grid. Six rates, two edges, nine starting points spanning each permitted interval, four spacings and seven weights: 3,024 frozen-response cases. The maximum absolute complex-response errors (equivalent to zero-phase amplitude differences due to common delay) were 0.0013421916 (5 Hz), 0.0053394665 (10 Hz), 0.0209401125 (20 Hz), 0.0776056749 (40 Hz). A single full-range 50% blend at 48 kHz yields errors 0.5001695372 (low) and 0.5001720311 (high), using a denser FFT grid. The 10 Hz policy greatly reduces observed error; these finite grids are not a global bound or listening/modulation test. Mid-band error may combine both edge errors. Neutral reconstruction is preserved by construction.

## Control responsiveness: rejection as general automation

With P=256 at 48 kHz, the f5 fade is 960 samples, first fade begins after P+2.5P samples if submitted before first L boundary, and successive fade starts are separated by ceil((2.5P+fade)/P)*P=1792 samples in the ideal always-ready case. Calculated complete range settling (no worker scheduling or design delays):

| step | low 150–800 Hz | high 1500–8000 Hz |
|---:|---:|---:|
| 5 Hz | 4.855 s | 48.535 s |
| 10 Hz | 2.428 s | 24.268 s |
| 20 Hz | 1.233 s | 12.135 s |
| 40 Hz | 0.636 s | 6.087 s |

These are modeled sample-clock durations, not measured wall-clock latency or PDC. No extra audio delay is introduced. This is not a suitable general-purpose fast automation solution. Keep f6 as reference for fine adjustments; use the existing exact-bank f4/f5 transition as a provisional discrete FIR setting change (transient plateau remains during the short crossfade) and minimum-phase IIR for continuously automated cutoff sweeps. Do not silently switch modes: phase and latency differ. For true fast linear-phase sweeps, investigate a bounded time-varying FIR engine (piecewise polynomial coefficient representation and precomputed spectral bases / block scheduling), compare with direct time-varying FIR oracle, and assess CPU before integration. No promise that arbitrary audio-rate cutoff automation is practical. For initial VST3 integration, resolve IIR dry/wet phase alignment, global bypass/PDC and latency mode policy first.

## Reproduction

```sh
src=tools/reference/ThreeBandCutoffTrajectoryStandalone.cpp
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. "$src" -o /tmp/f6test && /tmp/f6test
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. "$src" -o /tmp/f6san && ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/f6san
python tools/reference/three_band_trajectory_study.py
```

Full plugin build, Windows, EBU, listening and end-to-end profiling still pending. No Actions or GitHub writes.
