# MAR — executed JUCE parameter-layout audit

Baseline ca6dfb8, published on feature/phase-8. Recovered the locally reconstructed parameter source and verified Git blobs: Source/Parameters.h 34279db125163f8726c53148430a0650bdf706c7, Source/DSP/EQ/EQHostParameters.cpp 7210501555ac56a00c782c6578a410287f406e22, Source/Tests/EQIdentityTests.cpp aaa35eee468b434f5ee8dbc2480131f48cc6e525. The previously reported identity-test hash mismatch was a mismatched expected hash, not a difference in the actual local file.

Built a separate linked native probe using the actual createLayout and appendHostParameters implementation and JUCE 8.0.8 AudioProcessorValueTreeState in a minimal dummy processor. Linux x86-64, Clang 17.0.0, C++17, Release configuration with -O0 -DNDEBUG -g0, owner-supplied JUCE and Linux dependency archives extracted locally. CMake configuration and incremental JUCE compilation succeeded after time-limited retries. Executed probe: 49,413 assertions passed. Checked all 16 layouts: parameter counts, flags, unique text IDs and masked 31-bit hashes, reserved hash exclusions, matching base-layout prefix IDs, version hints and defaults. Probe blob 2d73a7a7ca811571a9d288b4c6af359995498f18.

| Multiband | EQ off | Legacy EQ | Fixed EQ | Automatic EQ |
| --- | ---: | ---: | ---: | ---: |
| Off | 36/36 | 37/518 | 37/859 | 883/884 |
| Minimum | 76/76 | 77/558 | 77/899 | 923/924 |
| Linear | 74/74 | 75/556 | 75/897 | 921/922 |
| Selectable | 77/78 | 78/560 | 78/901 | 924/926 |

Entries are automatable / total. Two exclusions in the largest layout: eq_latency_budget and multiband_latency_policy. This verifies JUCE runtime parameter flags, not actual exported VST3 parameter manifest, native SynthCatProcessor runtime, DAW automation, sample-accurate processing, DSP acceptance of every automation request or full old-state compatibility. Multiband phase remains latched at prepare unless the existing live-switch policy was prepared. FineQ worker can reject invalid or over-budget states and coalesces intermediate edits. No full current native checkout/build or full headless regression. No Actions requested, no main merge.

Reproduction: the standalone probe source is the exact locally executed file. Portable CMake entry point (adapted from the local absolute-path harness, not independently rerun):
```sh
cmake -S tools/reference/mar_automation_layout -B build-mar-layout -G Ninja -DSYNTHCAT_JUCE_DIR=/path/to/JUCE-8.0.8 -DCMAKE_BUILD_TYPE=Release
cmake --build build-mar-layout --parallel 2
./build-mar-layout/layout_audit
```
Requires normal JUCE native dependencies. The local harness used equivalent target sources, definitions and link dependency with absolute paths. The probe is not part of the JUCE-free 69-suite headless registry.
