# Architecture (v0.2.0)

## Signal path today
```
host buffer -> [input peak] -> ModuleChain -> [output peak] -> host
                                  |
                                  +- input_gain (anchored first, not bypassable)
                                  +- ...future modules (free order)...
                                  +- output_gain (anchored last, not bypassable)
                                  +- global bypass: crossfade to the latency-aligned input
```
Phases 3-8 add modules between the two gain stages (and the true-peak limiter anchored last). Metering and
analysis (phases 3, 4) read the signal without modifying it.

## Threads
| Thread | May do | Entry points |
|---|---|---|
| Message | allocate, build modules, change order, read state | `addModule`, `prepare`, `requestOrder`, `restoreOrder`, `setModuleBypass`, `get*Order` |
| Audio | process only: no allocation, locks or I/O | `ModuleChain::process` |

Communication is through atomics only: the module order is one `std::atomic<uint64_t>` (4 bits per slot, max 16 modules),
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
`<SYNTHCAT_STATE stateVersion="2"> <PARAM .../> ... <CHAIN order="input_gain,...,output_gain"/> </SYNTHCAT_STATE>`

- v1 (0.1.0): no CHAIN node -> default order. v2 (0.2.0): CHAIN node.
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
