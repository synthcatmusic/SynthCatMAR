# Phase 8.11 — consolidation audit B: exact archive and native VST3

Baseline 35c0488713a27e7b29b6f3b508de4ab6a6c340db. Owner supplied current GitHub ZIP. Recomputed Git tree recursively from all 702 archived files, executable bits and blob contents; exact match to remote tree 52257e023582372d42998f9e42ed5034bfe54407. Clean CMake/Ninja build of the 71 registered headless executables, GCC 14.2 C++17 Release, default scalar/SSE selection, -ffp-contract=off, completed successfully. CTest -j3 --output-on-failure: 71/71 passed, 0 failed, real time 11.00 s. Ten repeats each of eq_capture_lifecycle_test, fineq_hybrid_automation_test, fineq_block_state_replay_test, fineq_block_replay_handoff_test and fineq_async_state_replay_test: all 50 executions passed, 5.78 s. An additional serial full pass was interrupted by the tool time limit during test 70; not counted as a complete run. Concurrent tests are not proof of race freedom or deadline compliance. The hybrid automation allocation probe continued reporting zero tracked new/delete; some diagnostic callback outliers exceeded a nominal audio block budget. No actual display FPS guarantee.

Native Linux x86-64 JUCE 8.0.8 configuration from owner-supplied JUCE and dependency archives. Clang 17.0.0, CMake Release (requested -O1 -DNDEBUG -g0; JUCE config adds -O3), selectable multiband, SYNTHCAT_EXPERIMENTAL_EQ_AUTO=ON, VST3 enabled. Initial build failed on EQPanel.h groupDrag.emplace(): libstdc++ optional's is_constructible_v<GroupDrag> not satisfied under Clang. Fixed with explicit GroupDrag{} argument, preserving default initialization and the existing edit path. Exact tested EQPanel.h blob 2e0eaab47cd4f6e9e4183ffe24337f31131a35b5. Retried full VST3 target, both PluginProcessor.cpp and PluginEditor.cpp compiled, shared code and VST3 linked successfully, moduleinfo.json generated, no missing dependencies reported by ldd. Original 71 headless tests do not compile EQPanel.h; native-only one-line fix was tested in the native build, not a second complete headless pass. Native build produced compiler warnings, not a warnings-as-errors build. Project version remains 0.7.1 preview and IDs unchanged. ZIP checkout's build revision label is unknown. Actual binary SHA256 f62b9b1b790a2f27c299a144849e3601f836c8a4ca751356324f1a696b1017c0 (local diagnostic build, not release artifact).

Independent Linux SDK probe loaded the actual .so under Xvfb (dlopen, ModuleEntry, GetPluginFactory, create and initialize IComponent/IEditController, connect both IConnectionPoints, enumerate all exported ParameterInfo records, unique numeric IDs, disconnect/terminate/release/ModuleExit). PASS: 926 exported parameters; 924 kCanAutomate. Exactly two nonautomatable titles: Multiband Latency Policy (on prepare), id 865450244; EQ Latency Budget (on prepare), id 1468160409. Probe blob 126c2e9fad3e2b78add9a4420860bb0f031f10a5. This validates actual wrapper flags, not delivery of automation queues to process(), DAW recording/playback, DSP acceptance of every automated value, GUI rendering, or Windows compatibility.

Reproduce headless:
```sh
cmake -S tools/reference/eq/headless -B build-headless -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-headless --parallel 4
ctest --test-dir build-headless --output-on-failure -j3
```
After native VST3 build, on Linux:
```sh
clang++ -std=c++17 -O2 -I/path/to/JUCE/modules/juce_audio_processors/format_types/VST3_SDK tools/reference/MARVST3ParameterProbe.cpp -ldl -o mar-vst3-parameter-probe
xvfb-run -a ./mar-vst3-parameter-probe "/path/to/SynthCat Mastering Toolkit.vst3/Contents/x86_64-linux/SynthCat Mastering Toolkit.so"
```

Pending: full native SynthCatTests (including updated history/identity/audition/Grab/Sketch/render tests), official EBU corpus, Windows build and DAW automation/recall, rendered interaction and performance acceptance. No new Actions requested, no main merge. Do not mark 8.11 fully closed until these acceptance items are resolved or explicitly deferred.
