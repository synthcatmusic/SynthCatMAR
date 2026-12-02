# Architecture (v0.5.0 integration candidate)

## Signal path today
```
host input -> input peak + PRE capture -> ModuleChain -> output peak + POST capture + MeteringEngine
                                                                                              |
                                                                                              v
                                                                                  temporary MonitorMatrix -> host
```
The chain currently contains anchored input/output gain, with latency-aligned global bypass. PRE and POST capture and all loudness/peak measurements are read-only and precede the temporary audition. Stereo passes the master through unchanged; Mid/Side solos intentionally modify the audible signal. Future processing modules are introduced in Phases 5–8, with the limiter ordering defined before integration.

## Threads
| Thread | May do | Entry points |
|---|---|---|
| Message | allocate, build modules, change order, read state | `addModule`, `prepare`, `requestOrder`, `restoreOrder`, `setModuleBypass`, `get*Order` |
| Audio | process only: no allocation, locks or I/O | `ModuleChain::process`, meter, paired capture, audition |
| Analysis worker | assemble frames, FFT, averages, peak hold, stereo statistics, publish | `AnalysisWorker` |
| GUI/message reader | consume snapshots, paint, display smoothing/trails, update preferences | `AnalysisPanel` |

Chain-control communication is through atomics: the module order is one `std::atomic<uint64_t>` (4 bits per slot, max 16 modules),
bypass flags are atomics (or APVTS raw parameter values), UI mirrors (`getActiveOrder`, `isTransitioning`) are atomics.

## Module contract (`ProcessingModule`)
- `prepare()` may allocate; afterwards `getLatencySamples()` must not change until the next `prepare()`.
- `process()` is in place, receives at most 2048 samples and must be independent of how a stream is split.
- Must tolerate processing while bypassed: the chain keeps modules **warm** so un-bypassing never starts from a cold state.
- `reset()` must clear all state without allocating.

## Bypass and latency
- Per-module bypass: linear 20 ms crossfade between the module output and the module input **delayed by that module's latency**.
- Total latency = sum of module latencies. It is independent of order and bypass, so the host value never changes at runtime.
- Global bypass crossfades to the original input delayed by the total latency.

## Reordering
Order requests are coalesced (the newest wins). The chain runs a small state machine, sample-accurately:

`Idle -> FadingOut (15 ms, chain -> aligned dry) -> Holding (total latency + >= 2 ms, order swapped, modules reset) -> FadingIn (15 ms) -> Idle`

A new request during FadingIn retargets the fade without a discontinuity; during Holding it triggers another swap
before fading back in. At no time is the output silent or discontinuous; what listeners get is briefly
unprocessed (but time-aligned) audio. Anchors: modules marked `First`/`Last` always stay at the ends.

## State format
`<SYNTHCAT_STATE stateVersion="3"> <PARAM .../> ... <CHAIN order="input_gain,...,output_gain"/> <ANALYSIS .../> </SYNTHCAT_STATE>`

- v1 (0.1.0): no CHAIN node -> default order. v2 (0.2.0–0.3.0): CHAIN node. v3 (0.4.0): ANALYSIS display preferences. Older states default missing preferences; audition is never serialized.
- Older versions always load; newer versions load best-effort; unknown ids / duplicates / missing ids / anchor
  violations are repaired by `ModuleChain::sanitiseOrder`.
- **Never rename or reuse a parameter ID or a module ID.** New parameters: `<module_id>_<name>`; module bypass: `<module_id>_bypass`.
  `StateTests` freezes the existing IDs, ranges and defaults.

## Adding a module (checklist for later phases)
1. Implement `ProcessingModule` (preallocate in `prepare`, report fixed latency).
2. Add its parameters to `Parameters.h` with versioned IDs; add `<id>_bypass` if bypassable.
3. Register it in `SynthCatProcessor`'s constructor (`addModule`, set `Anchor` if it must stay at an end,
   `setBypassSource` with its bypass parameter).
4. Add module tests: bypass alignment with its latency, no allocation, block-size independence, frozen IDs.
5. Only then expose controls in the editor. Controls must drive real DSP.

## Invariants covered by tests (`Source/Tests`)
Unity bit-exactness; latency alignment at 44.1-192 kHz mono/stereo; click-free bypass and reorder (step bounds);
no output below the dry level during reorder; convergence to the exact new-order result; block-size independence
including transitions; reset counts; zero allocations during transitions; 60 s randomized soak; state migration.


## Metering (0.3.0)
`MeteringEngine` receives `const` pointers to the output buffer, so it cannot modify audio. It contains `LoudnessMeter` (K-weighting,
10 ms slices, M/S/I/LRA, RMS), one `TruePeakInterpolator` per channel and `ClipDetector`s. It publishes a `MeterSnapshot` through a
wait-free `TripleBuffer` and a 10-minute `LoudnessHistory` of atomic floats; the GUI polls both from its timer. Controls travel the other
way through atomics (`requestReset()`, `setOverThresholdDb()`), and the two metering parameters (`meter_over_threshold`, `meter_auto_reset`)
are normal APVTS parameters that never touch the audio. Details, definitions and validation: `docs/MEASUREMENT.md`.

## Analysis and audition (0.4.0)
Audio callback publishes paired PRE/POST samples through a bounded SPSC queue. The sole analysis worker assembles contiguous windows with 50% overlap through 4096 samples and 75% at 8192–32768 (Phase 5.7 candidate) and publishes active payloads through a triple buffer. GUI consumes snapshots without retaining slot references. Configuration is atomic; prepare/release and module registration require quiescent audio. Invalid/overflow/late module registrations return -1. The monitor matrix is after all analysis taps, with a 20 ms ramp for live transitions and immediate reset on host-declared non-realtime processing. See [ANALYSIS.md](ANALYSIS.md) and [PHASE_4_AUDIT.md](PHASE_4_AUDIT.md).

Phase 5.5b candidate: the saturation module is registered as a free module, bypassed by default, with fixed 112-sample latency, including when bypassed. See [SATURATION_HOST.md](SATURATION_HOST.md) for the new host parameter IDs, preparation-only factor selection, and unresolved validation. Prior phase descriptions are historical.

Current Phase 5 architecture: saturation registered between anchored gains; fixed 112 samples, warm bypass, live factor switching, nine APVTS IDs and immutable reference RMS lookup initialized outside processing. State format remains v3. Prior descriptions are historical. See [SATURATION_HOST.md](SATURATION_HOST.md).

Phase 6.5b candidate: Input Gain -> Saturation -> Output Gain -> Limiter -> POST analysis/metering -> temporary monitor. The limiter is registered after output gain with Last anchor. Existing state orders repaired to include limiter, default warm bypass. Latency including saturation 1656 samples at 48 kHz; host PDC reported at prepare, independent of bypass. See LIMITER_HOST_REGISTRATION.md.

Phase 6.5c3 candidate: variable lookahead bank allocated only at prepare, six warm lanes per active channel aligned to 20 ms maximum. Whole plugin delay 2376 samples at 48 kHz; fixed under bypass and control changes. See LIMITER_VARIABLE_LOOKAHEAD.md. No active routing changes.


## Phase 8.0b candidate: shared detector sources
Main input/output keep matching mono or stereo; the optional disabled-by-default Sidechain input is mono or stereo. Only main channels feed audio, master meters and monitor. Opt-in modules declare usesSidechain at prepare and receive a read-only SidechainContext during processWithSidechain; INTERNAL is local input, PRE and EXTERNAL read shared history delayed by the cumulative reported latency of preceding active slots. Context must not outlive the segment. History is preallocated only when needed, captures both sources before in-place processing, and survives reorder while existing module reset/hold applies. No change to chain audio delay or state schema. All shipping modules retain original path in this increment. See PHASE_8_EXPANDED_PLAN.md. Native host and integration validation pending.
