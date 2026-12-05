# MAR compressor modernization — increment H: presets, preview caching, local reference suite

Baseline c9b1ec2. Keep the six original presets' IDs, names, seven response settings and style-preserving semantics unchanged. Append 15 original style-specific starting points (three for each model, IDs 7–21). Group the menu into response presets and five model sections. Named style presets recall the seven response settings plus their style in a single existing parameter-history batch. Matching includes the style for named style presets; changing the style alone reflects Custom. All presets preserve makeup, stereo link, detector source, SC HP/LP controls, Auto Release, requested Lookahead and bypass. No new parameter IDs or DSP changes. These are engineering starting points, not listening-validated recommendations or hardware presets. Threshold must be adjusted to the programme.

Cache the 161 numerical wet/mixed transfer samples whenever the requested threshold/ratio/knee/makeup/mix/style changes, not on each repaint. Cache 49 numerical SC response fractions on effective cutoff/enable/sample-rate changes (irrelevant disabled cutoff edits do not invalidate). Initial transfer cache populated in the panel constructor. Path geometry is still built for the current graph bounds; live detector markers, history and meters remain live. Avoid 210 unchanged response sample evaluations per combined static-curve and SC-preview redraw. No measured native frame-rate or CPU claim. Existing 30 Hz UI timer remains unchanged. No added audio callback work.

## Local verification performed

GCC 14.2 C++17 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off: new CompressorModernizationHStandalone.cpp 75,689 checks passed; same 75,689 under ASan/UBSan with leak detection and halt on UB. Tests freeze original six names/values, check 21 unique response signatures and names, style-aware matching, valid ranges, nonfinite custom reflection, exact transfer cache values and independent bilinear Butterworth response reference, unchanged-key reuse and sanitised inputs. Exact tested Git blobs: presets afbef9b4f437c5d746610ddb68ff936023fe575c; preview cache 5be6614b15c1f88abab40b07f9ae2095ef85324a; H test c3187e3055eeba3bcad41ba02e438efc76a88772.

Added portable offline CMake/CTest project tools/reference/compressor, listing 20 standalone compressor reference suites. Release keeps assert enabled; GCC/Clang use -ffp-contract=off, MSVC /fp:precise. Optional ASan/UBSan config on GCC/Clang. History-cache test uses its verification-only option. Legacy differential comparison and allocator wrapping remain separate optional procedures, not enabled by this runner. The exact CMake blob ec0a7ceb8c5f196a7f83c4a3cfa65e7f1d350dd5 was configured and built locally with a seven-suite subset of reconstructed verified files:
- CompressorPresetsStandalone: PASS, including original history freeze/time-scale tests (assert-based, no count printed).
- CompressorModernizationHStandalone: 75,689.
- CompressorLookaheadStandalone: 1,784,149.
- CompressorLookaheadIntegrationStandalone: 12,584,968.
- CompressorLookaheadPolicyStandalone: 8,452.
- CompressorStylesStandalone (no optional legacy comparison): 1,544,537.
- CompressorStyleHostModelStandalone: 95,616.
CTest: 7/7 PASS, 16,093,411 reported checks plus assert-based preset/history checks. Most are per-sample or per-point checks, not independent test cases. The other 13 CTest entries have not been built or executed in this consolidated run. Network checkout fails DNS in the local environment; no full JUCE build is available. The seven-suite subset uses exact remote baseline header/test blobs and tested H blobs, not a compiled MAR plugin.

## Run locally from complete checkout

```sh
cmake -S tools/reference/compressor -B build-compressor -DCMAKE_BUILD_TYPE=Release
cmake --build build-compressor --config Release --parallel 4
ctest --test-dir build-compressor -C Release --output-on-failure
```

For GCC/Clang sanitizer run use a separate build directory, -DCMAKE_BUILD_TYPE=Debug -DMAR_COMPRESSOR_SANITIZERS=ON. Optional MAR_COMPRESSOR_TESTS selects a semicolon-separated subset. No JUCE or network fetching required by this reference project. Native editor and processor tests are separate.

## Remaining consolidation gate

New native assertions cover all styled presets, preserved controls, Style-dependent Custom and state reload, numerical cache reuse across snapshots, and one grouped preset Undo/Redo. They have not been compiled or run with JUCE. Before accepting this compressor as a validated native build, run all 20 reference tests, then one authorized Windows preview build with the full native suite and screenshots (including the earlier FineQ Range/Depth regression). Review native compiler/test failures, official EBU corpus availability, automation, preset/undo, graph drag, sidechain routing, bypass, requested/applied Lookahead and actual host PDC in FL Studio/REAPER. Compare CPU and redraw performance at minimum/normal/large editor sizes and listen to all five models. Do not equate completed source increments A–H with a release-ready plugin.

No new Actions requested. No main merge, new release, version bump, or standalone FineQ pin change.
