# MAR compressor consolidation — offline pre-build audit

Audited baseline cd2eddb against last successful MAR Windows preview 276108c (Build #87). Git comparison: 11 commits ahead, 0 behind, 61 changed files. Inspected compressor/module/chain wiring, latency and source-prefix policy, parameter layout and state tests, graph gesture and preset/history integration, and the previous FineQ contextual Range/Depth regression correction. This is a pre-build audit, not a complete native compile or formal proof. Full JUCE checkout unavailable (GitHub DNS lookup fails in the local container).

## Changes

1. Cache high/low-pass prewarped frequency targets and TPT coefficients. Recompute target tangent only when canonical cutoff or sample-rate preparation changes, and per-sample coefficients only while the corresponding frequency ramp advances. Reset refreshes both caches. Preserve all warm filter states, enable ramps, exact finite bypass and source semantics. No new parameter, delay or allocation. No measured full-plugin CPU improvement claim.
2. Correct frozen-parameter default assertion for the SC cutoffs. With single-precision normalisation, (12000-10)/(20000-10) converted back to Hz is 11999.9990234375 in the local float test. The legal 1 Hz snapped default remains exactly 12000. Check interval, legal default, acceptable initial raw representations and bounded roundoff, and six legal round trips. Do not change the actual parameter contract. This is a predicted native-test failure, not a failure observed in a native build.
3. Register existing CompressorDetectorSourceAudit in the portable compressor reference suite (21 entries). Retain prior FineQ positive Dynamic Range rejection test correction; native confirmation pending.

## Actual local results

Reconstructed all required standalone reference files and headers from the repository, checked Git hashes against cd2eddb (except intentionally modified filter/CMake files). GCC C++17 Release, -ffp-contract=off, assertions enabled: 21/21 CTest PASS, 50,886,655 explicitly counted checks plus three assert-based preset/history suites. The 20 original suites also built with CMake Debug ASan/UBSan and passed across two invocations: 19 passed before container call timeout; remaining CompressorLookaheadIntegrationStandalone separately passed (28.07 seconds). The registered routing audit was separately compiled and passed ASan/UBSan with leak detection and halt on UB. No sanitizer errors observed. Sanitizers do not prove absence of all races or allocations.

| Suite | Count or result |
|---|---:|
| CompressorCoreStandalone | 14,474,502 |
| StereoCompressorStandalone | 589,854 |
| CompressorMixStandalone | 480,033 |
| CompressorAutomationStandalone | 384,008 |
| CompressorBlockStandalone | 295,962 |
| CompressorPresetsStandalone | PASS |
| CompressorHistoryStandalone | PASS |
| CompressorHistoryCacheStandalone | PASS |
| CompressorGraphEditStandalone | 15,463 |
| CompressorDetectorTelemetryStandalone | 144,007 |
| CompressorSidechainFilterStandalone | 6,412,803 |
| CompressorFilteredKeyStandalone | 1,617,958 |
| CompressorAdaptiveReleaseStandalone | 2,822,500 |
| CompressorAutoReleaseIntegrationStandalone | 1,156,106 |
| CompressorLookaheadStandalone | 1,784,149 |
| CompressorLookaheadIntegrationStandalone | 12,584,968 |
| CompressorLookaheadPolicyStandalone | 8,452 |
| CompressorStylesStandalone | 1,544,537 |
| CompressorStyleHostModelStandalone | 95,616 |
| CompressorModernizationHStandalone | 75,689 |
| CompressorDetectorSourceAudit | 6,400,048 |

Separate differential audit of filter cache: 1,760,000 stereo frames bit-identical via memcmp, eight rates 8–384 kHz, rapid retargets, repeated requests, invalid cutoff/key, resets and repreparation; passed both Release and ASan/UBSan. Prior filter blob e1361b31498cd5d6187b6fc802b53004c07be484; new tested blob d26d2141287579203c0c8a0581565b70895c2af3; audit test 404e2792ff4803ae2efe3b96a4cde20acb509240. Updated tested CMake blob 2cf3c0e7c12bf4a80b7e8a8e476e1c036876240b. Original routing audit blob ab08cab2144ef5bac269abeec76303504d7bf039. GNU allocation-wrapper run of CompressorBlockStandalone: 295,975 checks passed, zero tracked allocations in the tested processing/reset/target updates. This is not a measurement of the complete plug-in callback.

## Reproduce

From complete checkout:
```sh
cmake -S tools/reference/compressor -B build-compressor -DCMAKE_BUILD_TYPE=Release
cmake --build build-compressor --config Release --parallel 4
ctest --test-dir build-compressor -C Release --output-on-failure
```

For sanitizer tests, separate build directory, -DCMAKE_BUILD_TYPE=Debug -DMAR_COMPRESSOR_SANITIZERS=ON with GCC/Clang. For the optional cache differential audit, provide the original header outside the production source tree:
```sh
mkdir -p /tmp/mar-cache-compare/baseline
git show cd2eddb35ac6736e0f80d5dd23d2e8d803cb09a9:Source/DSP/Dynamics/CompressorSidechainFilter.h | sed 's/namespace synthcat::dynamics/namespace legacy::dynamics/' > /tmp/mar-cache-compare/baseline/CompressorSidechainFilter.h
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off -I. -I/tmp/mar-cache-compare tools/reference/CompressorSidechainCacheAudit.cpp -o /tmp/mar-cache-compare/audit
/tmp/mar-cache-compare/audit
```
The cache differential audit intentionally is not a mandatory CTest entry because it requires the historical header. The legacy comparison options in the Auto Release and Style suites were not enabled in the consolidated CTest run; those earlier differential results remain separate.

## Remaining gate

- Native JUCE/MSVC build and all native tests, including earlier FineQ #88 regression, SC host parameters/state, graph gestures, actual bypass/reorder/PDC, UI snapshots and preset transactions.
- Actual DAW testing (FL Studio/REAPER), listening and CPU/FPS. Official EBU corpus availability must be checked separately. No release-ready claim.
- Run a single authorized preview Windows build, not multiple parallel release/test jobs. No new Actions in this audit, no main merge, version change, release or standalone FineQ pin change.
