# EQ Preview — Audit C: preset restoration and compatibility

Base: `SMT_EQ_Preview_Audit_B_Source.zip`. Local source candidate only. No GitHub writes, Actions, version bump, parameter ID changes, or DSP algorithm changes.

## Changes

- Extract parameter canonicalisation into `Source/State/ParameterCanonicalisation.h`. Build an index of known parameter IDs and scan the child tree once (removal itself may shift subsequent children). Keep the first correctly typed PARAM per known ID, remove duplicates and wrong-type children carrying that ID, restore missing/invalid values to legal defaults, clamp finite out-of-range values. Write the parsed numeric double to the tree rather than asking JUCE to reinterpret the original string. Unknown IDs and metadata survive. Existing APVTS conversion remains responsible for snapping discrete values.
- `PluginState.cpp`: remove every CHAIN node from the APVTS subtree, retaining the first CHAIN's order. ANALYSIS already followed that policy. No schema version change.
- `HostRestoreGate::dispatch`: read raw controls outside a mutex, then validate the restore epoch and dispatch while holding a mutex shared with restore entry/exit. Both live EQ workers use the gate. Reset debounce history when the epoch changes. Only the non-audio control worker and state callback acquire this mutex. Restore entry may wait for a control publication (including structural design) already in progress. This is not a real-time state API. An already queued bank may still become active during restoration; no sample-accurate or transactional guarantee across the entire plugin, ordinary parameter edits, or concurrent host restores. `prepareToPlay` is assumed quiescent as before.
- Added native APVTS regression for incompatible preset restore while prepared and recovery to the previous budget. The policy remains unchanged: while prepared, a request exceeding the budget is rejected with Needs Prepare and existing DSP/PDC retained; a compatible subsequent request can recover. A failed initial prepare still disables the EQ with zero EQ latency, requiring prepare again. Saved parameters remain requested values, not the last accepted DSP snapshot.

## Executed tests

GCC 14.2, C++17, JUCE 8.0.8 (actual core/events/data_structures modules):

| Test | Result |
|---|---|
| `audit_c_state_test.cpp` | 3,616 checks, 902 synthetic schema entries, first duplicate, wrong type, missing, NaN, exponent, comma, trailing junk, clamp, unknown ID preservation, XML round trip; PASS |
| `audit_c_restore_test.cpp` optimized | 12 grouped assertions; 2,000 restore scopes, 37,232 concurrent publications in measured run; no overlap; PASS |
| same ASan + UBSan | 12 grouped assertions, 2,000 restores; PASS |
| same TSan | 12 grouped assertions, 2,000 restores, 2,627 publications; PASS (GCC warns that atomic_thread_fence is not modelled by TSan; mutex synchronizes dispatch with restore entry/exit) |
| `automatic_host_controls_test.cpp` optimized regression | 108,974 checks; 1,000 updates; PASS |
| `PluginProcessor.cpp`, `PluginState.cpp`, `EQAutomaticHostIntegrationTests.cpp` | JUCE syntax checks with experimental automatic EQ enabled; PASS |

Concurrent publication counts depend on scheduling. The state test uses real ValueTree/XML but a synthetic 902-entry schema; it does not instantiate APVTS. No native full processor, graphics, VST3, DAW, latency/PDC host, or performance benchmark ran this increment. Full audit is not complete. Linux graphical dependencies are still missing.

## Reproduction
From project root, `J=/path/to/JUCE-8.0.8/modules`:

```sh
g++ -std=c++17 -O2 -pthread -I. tools/reference/eq/audit_c_restore_test.cpp -o restore_test && ./restore_test
g++ -std=c++17 -O2 -pthread -I. tools/reference/eq/automatic_host_controls_test.cpp -o host_test && ./host_test
# For ASan/UBSan replace -O2 with -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer.
# For TSan use -O1 -g -fsanitize=thread -fno-omit-frame-pointer instead.
g++ -std=c++17 -O1 -DNDEBUG -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_USE_CURL=0 -DJUCE_WEB_BROWSER=0 -I. -I"$J" tools/reference/eq/audit_c_state_test.cpp Source/State/PluginState.cpp "$J/juce_core/juce_core.cpp" "$J/juce_core/juce_core_CompilationTime.cpp" "$J/juce_events/juce_events.cpp" "$J/juce_data_structures/juce_data_structures.cpp" -pthread -ldl -lrt -o state_test && ./state_test
```

Next: Audit D, cumulative compatibility and build/test readiness. Execute the APVTS regression in the full linked plugin and evaluate restore wait times before acceptance.
