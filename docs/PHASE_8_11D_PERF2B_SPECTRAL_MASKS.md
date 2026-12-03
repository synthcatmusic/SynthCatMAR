# Phase 8.11d-perf2b — incremental neutral spectral masks

Base 5f14d4a. Extend the existing single-producer/single-consumer timing mailbox with complete per-lane spectral depth masks. Only minimum-phase enabled spectral Bell/Low Shelf/High Shelf nodes with exactly zero static gain and conventional dynamics off qualify for frequency/Q edits; mixed timing edits may share the same request. The static slot engine skips neutral gain bands, so no change to the preceding static DSP is needed. Full host decoding and reserve validation still precede publication. A non-neutral gain edit, source, shape, range, phase, topology, legacy region edit, or divergence of a prepared full-state alias still uses the structural path. Previously independent states stay independent.

Three preallocated mask slots per non-alias, non-neutral spectral detector lane. Each producer-owned slot caches its own last envelope, regenerating only changed masks with the existing exact formula. Maximum additional mask sample storage is 3*24*4097*sizeof(double) = 2,359,872 bytes (~2.25 MiB) per fully populated 8192 FFT bank, excluding vector metadata; banks can coexist during structural transitions. Allocation and mask math occur off the audio thread. Audio adopts read-only pointers and timing coefficients between STFT frames, detaches prior pointers before releasing their slot, retains reader ownership throughout frame processing, and preserves temporal attenuation history across updates. Reset clears histories but retains adopted masks; subsequent timing-only requests carry the current full mask configuration. The mailbox is paired with its prepared optimized engine; the pointer lifetime contract requires stopped prepare/destruction. No FFT, resolution, parameter, preset, PDC or graphical changes. Display incrementalRevision now covers mask or timing adoption; it does not mean settling or audible arrival. No click-free or universal deadline guarantee.

## Local validation

Changed core and test files matched local Git blob hashes. GCC C++17 -O2 -ffp-contract=off strict warnings: 360828 checks PASS; independent ASan/UBSan with leak detection: same 360828 PASS. New test covers six rates, mono/stereo, FFT 1024/8192, exact fresh-reference comparison after reset, independent expected temporal recurrence with preserved history, shape/invalid mask and full-state alias rejection, mid-frame deferral, subsequent timing edit, actual host-controller audio and bank/latency invariants at four rates, and concurrent producer/consumer processing with 2000 mask publications and final revision adoption. No TSan claim. Legacy staged fingerprint remains 545053d7d03d43fa.

The first expanded CTest run passed 25/26: the old stress test assumed Q always triggers a structural transition. The final test now asserts unchanged bank on Q edit, processes and checks adopted incremental revision, then changes range from -12 to -11 dB and retains structural-bank transition assertions. The older timing test continues to assert structural fallback for a Q plus nonzero gain edit. No removal of legacy or allocation checks. Final headless Release CTest 26/26 PASS. Expanded stress probe: 36 scenarios, 8527248 finite channel-sample values, fixed reserve, both transition routes, zero intercepted ordinary new/new[] and delete/delete[] in measured audio sections.

Representative direct run on local virtualized host, 257-sample blocks, 24 distinct masks/timings with shared detector settings; percentage of available block time, not whole plugin CPU:
| Configuration | Steady mean | Q incremental mean | Range structural mean |
|---|---:|---:|---:|
| 48 kHz, FFT 2048, overlap 4 | 2.94971% | 2.78369% | 5.67896% |
| 192 kHz, FFT 8192, overlap 8 | 25.9505% | 26.4404% | 50.8009% |
At 192 kHz, Q incremental p99 87.3356%, max 99.9729%; range structural p99 120.624%, max 124.32%. These are different edits in the same run, not a paired same-edit speedup measurement; scheduling and detector differences affect timing. Remaining structural overruns and other detector combinations require profiling on target hardware. No claim of full realtime validation.

Reproduce with the headless CMake/CTest commands in the consolidated audit and run the stress probe directly. Standalone:
```
g++ -std=c++17 -O2 -ffp-contract=off -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/eq/fineq_spectral_mask_test.cpp -o fineq_spectral_mask_test
./fineq_spectral_mask_test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread -I. tools/reference/eq/fineq_spectral_mask_test.cpp -o fineq_spectral_mask_san
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ./fineq_spectral_mask_san
```
Next perf2c: depth/range incremental edits, including detector group changes and neutral activation boundaries; non-neutral static filter updates need separately validated coordination. Native JUCE build and DAW tests still pending. No new Actions requested, no main merge, no release.
