# Phase 8.13a — Instance Manager foundation

The expanded Phase 8 plan calls for instance discovery and collision visualization with explicit lifecycle and process-boundary limits. Existing EQSpectrumWorker is editor-owned and its result is consumptive. AnalysisWorker is processor-owned, has a single GUI reader, and publishes contiguous FFT frames. Do not steal its mailbox or make publication dependent on open editors.

## Implementation and boundary

Add standalone C++17 InstanceSpectrumRegistry. Fixed capacity 64 registrations, distinct monotonically increasing session IDs (not persisted in project state), RAII leases, stream epochs and increasing sequence numbers. Reprepare invalidates old epoch; deregistration clears slot, replacement gets a new identity. Copy coherent 128-point spectra over 20 Hz–20 kHz; producer supplies sample rate, peak-amplitude dBFS stereo-mean-power convention, finite [-160,+60] dB values, capture timestamp. Consumer must exclude points beyond source Nyquist. Stale (>500 ms) or future payload not exposed; missing/stale registration remains discoverable. No host pointers, names, actual audio, filesystem or network. Mutex protects non-real-time registry operations; NEVER call join, read, publish, restart or remove from processBlock. Registry must outlive leases; producer shutdown and lease destruction/move must be serialized. No JUCE wiring yet. Scope is one registry in one loaded plugin module/process: no cross-process or MAR-to-standalone-FineQ discovery promised. Host project isolation is unresolved, so eventual sharing must be opt-in, with explicit grouping and clear source identity.

## Actual verification

GCC 14.2 C++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread: 280 deterministic assertions, 48,000 concurrent frame publications (8 producers), 20,000 snapshot reads (2 readers), no errors. Same result under ASan/UBSan with leak detection and halt on UB. Tests cover capacity, ID uniqueness/reuse protection, RAII teardown, epoch and sequence rejection, stale and invalid frames, spectrum coherence, self exclusion and fixed frequency grid. These are not a formal race proof; TSan, native host and CPU tests pending. Exact tested blobs: header 701caf2bd6136878bf9bf9f1a91dcd771fc3ff62 and test 63aa85f83f71f59ffe4029d8246cee065b1cf2b1.

Reproduce from repository root with GCC:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/eq/instance_registry_test.cpp -o instance-registry-test
./instance-registry-test
```
Or from VS 2022 x64 Native Tools Command Prompt:
```cmd
cl /nologo /std:c++17 /EHsc /O2 /W4 /I. tools\reference\eq\instance_registry_test.cpp /Fe:instance-registry-test.exe
instance-registry-test.exe
```
MSVC command not yet run.

## Proposed subsequent increments

8.13b: calibrated common-grid projection (physical Hz and Nyquist validity), optional publication from processor-owned worker with bounded cadence and explicit epoch invalidation on gaps/stop/reconfigure; no extra FFT if feasible. Ensure no additional realtime locks/allocations, no GUI-reader interference, no stale offline render data. Verify closed editor publication, lifecycle and resource use.
8.13c: independent spectral overlap indicator with energy floors, relative levels and frequency weighting, tests on synthetic signals and different sample rates. Overlap is a diagnostic hint, not a perceptual masking judgment or automatic EQ recommendation. No audio or parameter writes.
8.13d: opt-in manager, explicit group/selection, named sources where supported, remote overlay and overlap toggle, stale/empty/full feedback; test editor lifecycle, removal, multiple instances and different projects/hosts. 
8.13e: consolidate native tests, DAW multiple-instance test, CPU and update-cadence measurements; decide separately whether cross-binary/process communication is warranted. No IPC implementation in this increment.

No production parameter changes, no audio-path changes, no main merge, no Actions, no FineQ pin change.
