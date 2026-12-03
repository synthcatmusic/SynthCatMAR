# EQ Preview — Audit D: portability, build and acceptance readiness

Base: `SMT_EQ_Preview_Audit_C_Source.zip`, 529 files. All changes local. No changes to GitHub, CI configuration, release tags, version number, DSP algorithm, parameter IDs or VST3 identity.

## Findings and changes

1. The ordinary `scripts/build_windows.bat` and existing `build.yml` configure the default distribution, with all experimental EQ options OFF. A successful build using that path would not produce the automatic EQ preview. Added `scripts/build_eq_preview_windows.bat` with a separate build directory, explicit SELECTABLE multiband + automatic EQ ON, legacy/fixed EQ OFF, Release tests with `--fail-on-skip` and only missing official EBU allowed when no corpus is configured, VST3 build and no automatic install. Optional local JUCE source via `SYNTHCAT_JUCE_DIR`. The original script and workflow are unchanged. The new Windows script is not executed in this Linux environment.
2. Previously simultaneous experimental factory flags silently selected the highest-priority variant. Reject conflicting selections at CMake configure time. Verified the explicit failure before JUCE resolution. Add a visible editor-only `-EQ Preview` suffix (or legacy/fixed preview label); default distribution suffix remains empty. No identity or version bump. Full CMake generation/linking and visual label still need confirmation.
3. Reproducible headless CMake/CTest project under `tools/reference/eq/headless`: 13 existing independent executables, C++17, portable thread linkage, precise floating-point settings, optional forced scalar fallback, separate MSVC test-executable stack reserve of 8 MiB (not the plug-in or host stack). No JUCE downloads or graphical dependencies. The source tests requiring actual JUCE are not included in this headless subset.
4. Source-level identity audit: compare the 78 existing textual IDs to the original uploaded Phase 8 base, derive 824 EQ IDs from the existing schemas and naming functions, check 902 IDs for duplicates and hash collisions with JUCE 8.0.8's actual 32-bit algorithm and optional 31-bit mask. Verify the manufacturer `SyCt`, plugin `SCmt`, product name, version 0.7.1 and VST2 replacement setting. A separate actual juce_core executable compares all 902 generated hashes with `String::hashCode`. No VST3 wrapper was built. Added `EQIdentityTests.cpp` to the native suite to check all 16 multiband/EQ layouts, counts, registered IDs, hashes, unchanged legacy prefix/version hints/defaults/ranges/steps/automation, EQ automation policy, bypass parameter and program count. This native test passes syntax only; execution is pending.
5. `docs/EQ_PREVIEW_ACCEPTANCE.md` records build, regression, DAW, PDC, GUI, state and rollback gates. The stable and preview binaries intentionally share the same identity; do not install both into scanned folders and do not overwrite a production project.

## Executed evidence (Linux Debian 13 x86-64, CMake 3.31.6, Ninja)

| Configuration | Result |
|---|---|
| GCC 14.2 Release, default SIMD selection | 13/13 CTest executables pass |
| Clang 17.0.0 Release, default SIMD selection | 13/13 pass |
| GCC 14.2 Release, SMT_EQ_FORCE_SCALAR=1 | 13/13 pass |
| Source-level legacy IDs, EQ IDs and plugin metadata | 78 + 824 = 902 unique IDs, 902 unique hashes per mask |
| Actual JUCE 8.0.8 core String::hashCode comparison | 902/902 generated IDs match |
| Conflicting factory flags | Expected CMake failure before resolving JUCE |
| EQIdentityTests.cpp, real JUCE headers | GCC C++17 syntax pass |

The 39 test executions are 13 existing suites repeated in three configurations, not 39 distinct DSP algorithms. CTest output logs are included in the separate results archive. The scalar build compiles the fallback where the SIMD option applies; it is not an ARM or Windows run. Tests use synthetic audio and scheduling-dependent counters. No new sanitizer runs, full plugin benchmarks or native host/graphics/APVTS runs in Audit D. Previous Audit A-C evidence is not a substitute for these gates. Allocation tests in the headless subset only count the ordinary new/delete operations they instrument.

## Reproduction

From the extracted project root:

```sh
cmake -S tools/reference/eq/headless -B build-headless -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-headless --parallel 4
ctest --test-dir build-headless --output-on-failure
# Add -DSYNTHCAT_EQ_HEADLESS_FORCE_SCALAR=ON in a separate build for the scalar fallback.
# For a second compiler, use -DCMAKE_CXX_COMPILER=clang++ in a new build directory.
python tools/reference/eq/audit_d_identity.py ids.tsv
# Optional actual JUCE core hash comparison, Linux:
J=/path/to/JUCE-8.0.8/modules
g++ -std=c++17 -O1 -DNDEBUG -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_USE_CURL=0 -DJUCE_WEB_BROWSER=0 -I"$J" tools/reference/eq/audit_d_juce_hash_test.cpp "$J/juce_core/juce_core.cpp" "$J/juce_core/juce_core_CompilationTime.cpp" -pthread -ldl -lrt -o hash_test
./hash_test ids.tsv
```

On Windows, run `scripts\build_eq_preview_windows.bat` from a clean source extraction. The script does not use Actions, and stops on a failed configuration, test or build. For an optional headless MSVC build use `cmake -S tools/reference/eq/headless -B build-headless-msvc -G "Visual Studio 17 2022" -A x64`, then build with `--config Release` and run `ctest --test-dir build-headless-msvc -C Release --output-on-failure`.

## Remaining gates

MSVC compilation, Debug CRT allocation tracking, full native APVTS/persistence and graphics tests, actual VST3 linking, official EBU corpus, plugin performance and host PDC/sidechain/listening acceptance remain pending. Local pkg-config still cannot locate freetype2, fontconfig, xrandr or alsa; prior full JUCE build is blocked on missing Linux development headers. No changes to the existing CI workflow or remote branches. The source is a preview candidate, not an installable binary or a release. No claim of complete cross-platform validation.
