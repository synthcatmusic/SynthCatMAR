# Phase 8.9e — automatic EQ host integration candidate

## Scope

`AutomaticEQHostControls.h` binds the existing fixed host control schema to the previously tested `AutomaticEQBridge`. `EQHostModule` now has a third opt-in automatic mode. `EQHostParameters` appends one choice, `eq_latency_budget`, version hint 11, after all 823 experimental EQ parameters (824 total). The existing parameter identities, choice indices, version hints, defaults and factory modes are preserved. Automatic mode uses the three-phase/ spectral schema from 8.9c. Bypass remains automatable; all other EQ controls remain deliberately non-automatable in this increment. A separate experimental build flag `SYNTHCAT_EXPERIMENTAL_EQ_AUTO` defaults OFF; if explicitly enabled it takes precedence over the fixed and earlier host variants. The module remains bypassed and all bands/regions disabled by default. No change to product version, main, remote branch or CI.

## Latency and control lifecycle

Budget indices: 0 = minimum intrinsic delay of the initial configuration at prepare; 1 = 4096; 2 = 12000; 3 = 20992 samples. The maximum is 8192 FIR delay + 512 partition + 8192 FFT + 4096 hop. Changes of budget selection, or requests needing more than the reserved latency, require reprepare. During audio the old accepted bank continues; no PDC change. If a stopped prepare itself fails, the module is unavailable/dry with zero module latency rather than retaining stale DSP. The chain already compensates its local/global dry paths and propagates the total latency to the host. A true DAW PDC test remains necessary.

The automatic mode caches raw APVTS atomics at construction; a single control worker sleeps 10 ms between observations, and performs all expensive configuration work away from the audio thread. Two equal snapshots trigger a submission; four consecutive changed polls also trigger a submission to prevent starvation during a continuous gesture. Busy results retry; rejected and needs-prepare results are not retried until the requested snapshot changes. Poll timing is nominal, not a hard latency bound; computation, scheduling, bridge adoption, ramp, reserved audio delay and structural warmup still contribute. Ordinary multi-parameter gestures are not transactional or sample-accurate. Offline render determinism under changing parameters has not been validated; no automation enablement claimed.

`HostRestoreGate` brackets the existing `apvts.replaceState` call with a depth/epoch guard, so the automatic worker discards snapshots overlapping this known bulk restore. A complete pre-restore snapshot can already be queued; the subsequent restored snapshot supersedes it. The guard is not a general preset transaction, does not suppress APVTS's independent bypass updates, and requires the normal quiescent prepare/release lifecycle. The legacy 8.9a worker is unchanged. The gate's overlap logic was tested deterministically, not with concurrent real APVTS restores. Normal saved-state canonicalisation remains the original processor's responsibility.

`eqControlStatus`: -1 absent; 0 stopped; 1 accepted/ready; 2 rejected; 3 unavailable; 4 needs prepare; 5 busy. `eqAcceptedRevision` tracks accepted control snapshots (including initial prepare); `eqRequestedBankRevision` and `eqAppliedRevision` track requested and active structural banks in automatic mode, NOT incremental ramp completion. Revisions restart on successful prepare. These separate atomic observations are not one coherent telemetry transaction. For stopped/unavailable state, do not interpret an earlier revision as a live signal. The UI will need actual incremental-settling telemetry and clear pending-state presentation later.

## Results (GCC 14.2, Debian, local)

* New controller optimized: 98,639 checks, 1000 concurrent publications, 1416 callbacks, no failures.
* ASan/UBSan: 210,699 checks, 1000 concurrent publications, 3140 callbacks, no failures.
* TSan concurrency subset: 175,242 checks, 1000 concurrent publications, 2696 callbacks, no detected races. GCC warns TSan cannot instrument atomic_thread_fence; the restore-gate path was not exercised in this TSan subset. Do not claim concurrent restore coverage.
* Existing automatic EQ regression optimized: 753,812 checks, 2000 concurrent publications, 744 callbacks, 40 structural revisions, no failures.
* Four sample rates (44.1/48/96/192 kHz), mono and stereo, static and dynamic edits, pending structural revisions, fixed Linear/Spectral transitions, invalid/NaN rejection, budget rejection/reprepare, gesture coalescing, gate rejection during and across simulated restores, -12 dB Bell settled audio tolerance 0.002 dB. The new controller concurrency test uses only static incremental edits; the prior automatic regression exercises structural publication.
* Applied all six installer edit functions on a disposable extraction of the supplied phase-8 archive, copied candidate EQ and test sources, then GCC syntax-checked PluginProcessor.cpp, EQHostParameters.cpp and EQAutomaticHostIntegrationTests.cpp against actual JUCE 8.0.8 headers with the automatic factory flag enabled. PASS. Archive has no git metadata: did not execute the real installer's git preflight on that archive. The real installer continues to reject wrong base, dirty checkout or non-phase-8 branches. It now includes the extra prefix context helper and native EQ tests; do not run the old 8.9b probe installer after it.
* No full VST3 link or APVTS/preset test execution: system graphics development dependencies remain missing. New native test source covers append-only IDs, state recall, worker publication, stable total PDC, structural bank adoption, over-budget rejection and legacy budget default. It has only been syntax-checked. No MSVC/DAW validation, no fresh callback allocation or performance benchmark; prior measurements apply only to earlier tested paths. GUI integration not started.

## Reproduction

From the package root:

```sh
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -I. -pthread tools/reference/eq/automatic_host_controls_test.cpp -o host_test
./host_test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I. -pthread tools/reference/eq/automatic_host_controls_test.cpp -o host_san
./host_san
g++ -std=c++17 -O1 -g -fsanitize=thread -fno-pie -no-pie -I. -pthread tools/reference/eq/automatic_host_controls_test.cpp -o host_tsan
./host_tsan concurrent
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -I. -pthread tools/reference/eq/automatic_eq_test.cpp -o auto_regression
./auto_regression
```

On an exact clean `bb4b17bee6a0d6c3ebdec88f5e53636f9cac8b11` phase-8 checkout: `python apply_8_9a.py /path/to/checkout` (dry run), then explicitly `--apply` after review. The historical installer filename is retained for compatibility; it now contains cumulative 8.9e changes. Use JUCE 8.0.8 and configure CMake with `-DSYNTHCAT_EXPERIMENTAL_EQ_AUTO=ON` for the experimental factory. Full native testing and host validation are gates, not completed tasks. Do not push or merge without the project's normal approval.
