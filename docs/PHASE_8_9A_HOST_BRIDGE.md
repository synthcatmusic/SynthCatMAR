# SMT Phase 8.9a — experimental host bridge (local candidate)

Reviewed base: `feature/phase-8`, `bb4b17bee6a0d6c3ebdec88f5e53636f9cac8b11`. No remote writes, commits, pushes, workflow dispatches or releases. No modification to main. The source package is cumulative through 8.8d.2. Native registration is a local installer, not an already applied Git patch or a built plugin.

## Design

* `HostHybridBridge.h`: fixed four ownership slots. Producer constructs banks on the control thread, publishes using an atomic index, coalesces pending configurations and destroys only reclaimed banks. Audio adopts a target at the start of a processing chunk, warms it for 50 ms, then uses a 20 ms unity-sum smoothstep crossfade including both exact endpoints. A started transition finishes before the next pending target begins. Reset is allocation-free and restarts the warmup of an in-progress target, without accessing pending producer-owned state. A revision counter distinguishes acceptance from audible completion. Sample rate and channel width remain fixed between stopped preparations. The bridge adds no buffer latency; control changes are deliberately delayed.
* `EQHostControls.h`: stable band indices and 20 fields per band; 24 bands; Minimum and experimental Analog modes. The detector follows the selected audio band's frequency and Q; adaptive options are toggles, using existing defaults for margin, baseline and learning gate. Band order is fixed 1–24 in this host mapping. Reject non-finite/out-of-range controls, incompatible mono placement, invalid notch/BP/all-pass orders and active dynamics on unsupported shapes. Incompatible snapshots do not replace the live bank. At prepare with invalid settings, use a neutral bank and report rejected. Finite float overflow at the conversion boundary is replaced with zero rather than cast to infinity.
* `EQHostModule.h`: implements the existing `ProcessingModule` contract. Float-to-double bridge and compensated PRE/external keys via the real `SidechainContext::read` API. No audio-thread allocations, locks, worker joins, parameter-tree access or coefficient design in this adapter. One control worker polls cached raw APVTS atomics at 25 ms intervals; require two consecutive equal observations, then publish. This is debouncing, **not transactional or sample-accurate automation**. All controls except the standard chain bypass are intentionally marked non-automatable. Stop/join on stopped prepare/release/destruction, never process/reset. Whole-bank warmup can reset dynamics/learning and temporarily double processing; not a hard-real-time performance guarantee. This approach does not yet reuse the staged static engine for live changes.
* `EQHostParameters.h/.cpp`: append 482 parameters (24 x 20 plus `eq_bypass` and `eq_phase`) with version hint 9. Stable IDs `eq_band_01_enabled` etc. Existing parameter IDs/order unchanged. Default bypass ON, all slots disabled, Minimum Phase. Ratio text uses `:1`. Choices use documented enum order; no renumbering. No new parameter IDs in default factory OFF.
* Installer `apply_8_9a.py`: checks exact base, clean git worktree, development branch name, all replacement anchors and conflicts before writing. Dry run by default. Inserts module `eq` before the existing final anchors; the chain itself keeps its existing routing and bypass implementation. Appends `EQHostParameters.cpp` to the build, links `Threads::Threads`, adds native test source, and introduces `SYNTHCAT_EXPERIMENTAL_EQ=OFF` by default. Existing factory modes remain as before. Explicit constructor flag enables the EQ for native tests even with factory option OFF. Module status and applied revision query APIs are provided for future editor use. No edits to existing DSP modules, PluginState schema or ModuleChain implementation. Existing state canonicalisation supplies defaults for absent parameters; native roundtrip/legacy tests authored but not executed.

## Local evidence, 2026-12-03

GCC 14.2.0, Linux. Exact source from previous ZIP. `git hash-object Source/DSP/Sidechain/SidechainHistory.h` matched the remote Git blob `3ccf60cdc8678b6b77a13d5859a4f5fbbdbabda0`. All 22 replacement anchors across the five target files were checked against the exact GitHub commit; each occurred once. The installer Python syntax check passed. The installer was not applied to a full real checkout because no complete checkout is available in this environment. No attempt to claim a native build from this evidence.

| Test | Result |
|---|---|
| `host_hybrid_bridge_test`, optimized | 629,515 checks, 200 concurrent updates, zero failures |
| same, ASan+UBSan | 751,590 checks, 200 concurrent updates, zero failures/diagnostics |
| same, TSan | 1,100,082 checks, 200 concurrent updates, zero failures/diagnostics |
| allocation/deallocation probe | ordinary new/new[] 0, delete/delete[] 0, 204,800 stereo frames, revision 2 applied |
| 8.6c `phase_hybrid_test` regression | 1,191,333 checks, max normalized comparison error 0 |

Concurrent loop check count depends on scheduling; numbers are not a count of distinct test cases. Test covers 44.1/48/96/192 kHz, mono/stereo, variable chunks, real 333-sample key history, float conversion equality to direct engine, explicit old/new-bank crossfade reference, final revision, invalid config, reset, silent programme/active key, non-finite input, and concurrent publication/reclamation. Sanitizer results apply to the pure C++ bridge, not JUCE or the worker integration. Allocation probe tracks ordinary C++ allocation/deallocation only; not a full malloc-family audit. No benchmark of the complete chain in this increment.

## Reproduction (from package root)

```sh
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/eq/host_hybrid_bridge_test.cpp -o /tmp/eq_bridge && /tmp/eq_bridge
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -pthread -I. tools/reference/eq/host_hybrid_bridge_test.cpp -o /tmp/eq_bridge_san && /tmp/eq_bridge_san
g++ -std=c++17 -O1 -g -fsanitize=thread -no-pie -pthread -I. tools/reference/eq/host_hybrid_bridge_test.cpp -o /tmp/eq_bridge_tsan && /tmp/eq_bridge_tsan
g++ -std=c++17 -O3 -Wno-mismatched-new-delete -I. tools/reference/eq/host_bridge_allocation_test.cpp -o /tmp/eq_bridge_alloc && /tmp/eq_bridge_alloc
g++ -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/eq/phase_hybrid_test.cpp -o /tmp/phase_hybrid && /tmp/phase_hybrid
```

## Native validation gate (NOT executed)

JUCE 8.0.8 is not installed here and codeload.github.com could not be resolved. Do not mark the module compiled or VST3-ready. On a clean local branch at the reviewed SHA (extract package outside the worktree):

```sh
python /path/to/package/apply_8_9a.py /path/to/SMT
python /path/to/package/apply_8_9a.py /path/to/SMT --apply
# review git diff and untracked source; no commit is made
cmake -S /path/to/SMT -B build-eq-test -DSYNTHCAT_JUCE_DIR=/path/to/JUCE-8.0.8 -DSYNTHCAT_EXPERIMENTAL_EQ=OFF -DSYNTHCAT_BUILD_TESTS=ON
cmake --build build-eq-test --config Release
ctest --test-dir build-eq-test -C Release --output-on-failure
# only after native tests pass, build separate factory-ON candidate
cmake -S /path/to/SMT -B build-eq-plugin -DSYNTHCAT_JUCE_DIR=/path/to/JUCE-8.0.8 -DSYNTHCAT_EXPERIMENTAL_EQ=ON -DSYNTHCAT_BUILD_TESTS=OFF
cmake --build build-eq-plugin --config Release
```

`EQHostIntegrationTests.cpp` tests parameter suffix, unchanged old IDs, neutral legacy restore, default bypass bit equality, same chain latency and saved Bell attenuation. It has not been compiled or run. Factory-ON historical exact-count assertions are not yet updated; use factory-OFF for regression, explicit constructor for native EQ tests. Verify the JUCE attributes/signatures, editor navigation with an unrepresented module, Windows thread/stack requirements, snapshot consistency on state restore, prepare/release lifecycle and host automation restrictions, native sidechain and block sizes, allocation instrumentation including malloc, and full-chain real-time CPU before accepting. Expose status in the UI before enabling for users. Generic host parameter controls only; no EQ GUI yet.

## Scope and next increment

Minimum and experimental Analog static/dynamic only; Linear Phase and Spectral Dynamics remain in the package as independent cores, **not registered**. The fixed-latency ModuleChain contract requires an explicit stopped-prepare latency policy for those engines, with aligned dry paths and correct PDC; do not make a live change to reported latency in the audio callback. Future work: native JUCE integration build, parameter transaction/automation and tests, band order persistence, smoother dynamic edits and source retargeting, mode policy, latency and PDC, spectral telemetry, editor. Analog still has known fidelity and MSVC precision limitations. No full historical regression, no production status, no DAW validation.
