# Phase 7.3g2 — experimental chain integration

Base: `feature/phase-7` at `f9d94470ef1054eaa691859b58d8b327da8c0dd0`. This is a local patch, not a remote commit, release, or version bump. Reconstructed compile inputs from the archived `17c4152` source plus the four multiband headers and two modified test/benchmark sources verified against the GitHub blobs; remaining upstream differences concern docs and standalone tools not in the integrated build. Reused the verified 7.3g1 routing core and its IIR/staggered-FIR dependencies. The patch is self-contained against f9d9447; it does not require applying the preceding experimental research patches. Earlier research archives remain separate.

## Implementation and policy

- `ThreeBandModule` implements `ProcessingModule`. Registers `multiband` after `transient_shaper` and before the anchored output gain and final true-peak limiter in the experimental processor. It is reorderable and warm-bypassed by default. `SynthCatProcessor` can explicitly construct an experimental Minimum Phase or Linear Phase instance; the usual constructor and factory (default configuration) remain unchanged.
- CMake cache option `SYNTHCAT_EXPERIMENTAL_MULTIBAND=OFF|IIR|FIR` selects the factory configuration at compile time. Mode is fixed for the lifetime of that processor. IIR and FIR use fixed 180/2500 Hz cuts, P256 for FIR, identical provisional -18 dB threshold, 2:1 ratio, 6 dB knee, 10 ms attack, 100 ms release and Peak/100% link in all three bands. No new APVTS IDs, state schema changes, host mode/cutoff automation, worker lifecycle, GUI, audition controls or user presets. Programmatic activation only via `ModuleChain::setModuleBypass`. The public default OFF build is not affected. Unsupported prepare leaves module inert and adds zero latency; supported rates and channel layouts tested. Reset is single-owner and no FIR producer runs in this increment.
- `ModuleChain` owns the outer raw latency-aligned bypass; the underlying core keeps internal phase-compensated Dry/Wet. Raw steady bypass is exact for ordinary finite test signals; no claim of transparent IIR bypass/reorder fades (raw versus phase-rotated signal can interfere). Local phase-matched mix and raw bypass are intentionally distinct. Chain reset/reorder and global bypass are tested for finite output and allocation behavior, not listening quality. Host PDC, live mode switch and dynamic cutoffs remain unvalidated. No auto activation via state restore.
- Latency is immutable between prepares: IIR adds 0 samples, FIR adds round(.020*Fs)+256 samples, including bypass. Processor reports the total via its existing setLatencySamples call. At 48 kHz total is 2376 IIR / 3592 FIR samples (49.50 / 74.83 ms). No claim that entire plugin is zero-latency.

## Reproduction

On a clean checkout of the base branch, run `git apply --check /path/to/phase-7.3g2.patch` followed by `git apply /path/to/phase-7.3g2.patch`. The overlay directory duplicates the patch's resulting files for inspection; do not overwrite newer branch edits. The patch was applied to a temporary repository with the exact base versions of the affected files, and all nine resultant files compared byte-for-byte to the compiled sources. No EBU audio or other external fixtures are included.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSYNTHCAT_JUCE_DIR=/path/to/JUCE-8.0.8 -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=OFF
cmake --build build --target SynthCatTests SynthCatMasteringToolkit_VST3 --parallel 2
SYNTHCAT_EBU_TEST_DIR=/path/to/extracted/ebu xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
# Experimental factory variants: configure each one and build VST3; no UI activation yet.
cmake -S . -B build -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=IIR
cmake --build build --target SynthCatMasteringToolkit_VST3 --parallel 2
cmake -S . -B build -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=FIR
cmake --build build --target SynthCatMasteringToolkit_VST3 --parallel 2
```

## Observed local results

Debian Linux, GCC 14.2, JUCE 8.0.8, CMake 3.31.6, Ninja 1.12.1, Release with -O2 -DNDEBUG, Xvfb. All 149 registered suite results (24,969 checks) passed, zero failures, zero skips, exit 0. Official EBU metering harness: 64/64 required original WAVs, 118 comparisons, zero numerical failures, missing or invalid files. This is regression of the existing metering implementation, not certification or a test of compressed EBU program loudness. New multiband processor tests: 216 checks across three subtests, including 24 rate/channel/mode configurations with default bypass and active reference checks, legacy order repair, global bypass, irregular chunks up to 4097, reorder and tracked callback allocations (zero in the tested scenarios). Active reference uses the same previously validated routing core with fixed delay, not an independent end-to-end DSP oracle. Allocation tracker reports linker-wrapped malloc/calloc/realloc plus operator new; not exhaustive platform-wide allocation coverage. Existing warnings (including float equality and conversions in experimental headers) remain; build is not warning-free. VST3 linked for OFF, IIR and FIR and generated its manifest; build restored to OFF afterwards. Factory variants are build-only, not host-loaded or listened to. Full suite executed with factory OFF and explicitly constructed IIR/FIR processors. No new ASan/UBSan run of integrated JUCE plugin; prior standalone results are separate. No Windows, real DAW PDC, performance benchmark of integrated module, dynamic FIR producer, or public release validation. Logs and hashes attached.

## Next

7.3g3: add APVTS stable IDs and safe defaults, parameter state round-trip and migration tests. Consider requiring a stopped transport/reprepare or separate fixed-latency policy for phase mode changes rather than changing latency from a callback. Keep FIR cutoff generation off the audio thread, with worker lifecycle and explicit export semantics. Measure integrated CPU, verify bypass transitions and real host PDC before release. No CI dispatched, no GitHub write, no main merge.
