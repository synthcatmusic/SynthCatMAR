# Phase 7.3d2 — standalone per-band dynamics automation

Base: 6822f83cda480acbc0e85ca65bd591955560d985. The tested local candidate reconstructed the four multiband headers and two compressor dependencies from this base and verified their Git blob hashes. This commit promotes the two modified headers, the independent automation test and mixer recheck from that candidate. It is not a full-plugin validation.

## Implementation

ThreeBandDynamicsCore::setDynamicsTargets and ThreeBandMixCore::setDynamicsTargets accept three band settings on the processing owner. Prepared threshold, slope (1/ratio - 1), knee, attack and release coefficients, Peak/RMS blend and link ramp over round(.020*Fs) samples. Repeated targets do not restart ramps; retargeting starts from the current value; reset snaps to latest targets. Six detector lanes per band remain warm. Fixed crossover, latency, mixer semantics, production processor, APVTS and host automation are unchanged. Prepare must be quiescent and setters must not run concurrently with processing.

## Recorded local candidate validation

Debian 13, GCC 14.2.0, C++17. Mixer recheck: 2,943,174 checks in 36 configurations both before and after the patch. Automation: 2,809,309 checks in 18 configurations (six sample rates from 44.1 to 192 kHz, partitions 128/256/512), optimized and ASan/UBSan builds, maximum independent oracle gain error 1.84463555541e-13, no sanitizer diagnostics. Ordinary global new/new[] instrumentation: 2,809,328 checks, positive allocation control, no tracked allocations in tested processing/reset/target regions. This is not exhaustive malloc/aligned allocation coverage. The independent oracle uses actual crossover samples with closed-form ramps, separate six-lane recurrence, knee law, RMS and dB blending. It validates dynamics, not an independent end-to-end crossover. Random block vs single-sample calls compared exactly. Repeated targets, retargeting, invalid values and reset were tested. The mix test uses bitwise neutral output and block equivalence. The EBU WAVs were staged, not rerun.

The modified production-prototype header blobs and automation test blob were checked against the local candidate before promoting them. No whole-plugin build, Windows DAW, integrated performance or official EBU rerun is claimed.

## Reproduction from repository root

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandAutomationStandalone.cpp -o /tmp/automation
/tmp/automation
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -DSYNTHCAT_TRACK_NEW -I. tools/reference/ThreeBandAutomationStandalone.cpp -o /tmp/automation-alloc
/tmp/automation-alloc
g++ -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I. tools/reference/ThreeBandAutomationStandalone.cpp -o /tmp/automation-san
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 /tmp/automation-san
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/ThreeBandMixRecheck.cpp -o /tmp/mix-recheck
/tmp/mix-recheck
```

Remaining: complete source reconstruction and regression, full engine timing including partition boundaries and small host buffers, crossover live transition/latency policy, pre-ringing/listening, production module registration, telemetry, APVTS and audition/export policy, host validation. No Actions dispatch, main mutation or release in this increment.
