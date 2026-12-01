# Phase 7.3h2 — Multiband editor

Local experimental candidate. No remote writes or Actions. Incremental patch applies on 7.3h1; cumulative patch applies on the changed-file baseline of f9d9447. The source remains version 0.6.0; this is not a release. The overlay contains the cumulative changed files, not a complete checkout or a compiled plugin.

## Design

- ThreeBandPanel is constructed only when multiband APVTS IDs exist. OFF retains its previous navigation and parameter schema. Experimental IIR has two cutoff controls; experimental FIR explicitly shows the fixed 180/2500 Hz crossovers. No phase selector, mode switch, FIR automation, or DSP modifications. The logarithmic band strip displays the requested target regions, not a measured frequency-response curve, crossover slopes, or instantaneous IIR coefficients.
- LOW/MID/HIGH tabs expose all eleven per-band controls in a compact two-column layout. APVTS slider, button and combo box attachments are retained for the life of each page, including hidden pages. Global mix and bypass are accessible. Solo/Mute affect exported audio; there is a visible warning plus tooltips. Parameter IDs, ranges, state and DSP behavior are unchanged. Linear control ranges are inherited; a logarithmic GUI mapping for time controls is a possible ergonomic refinement.
- Three-band internal sample-peak input/output and signed internal GR (dB) come from actual completed history bins, not simulated graphics. Peak display floor -72 dBFS and ceiling +12 dBFS, bar fill -60..0 dBFS; GR graph 0 to -24 dB, clipping beyond plot range. GR is internal even while bypassed; peak output is pre global mix/bypass. Status is requested bypass, not a claim about a completed chain crossfade.
- At most 512 bins per full snapshot, one latest-bin probe per refresh. Full copy is skipped for an unchanged publication sequence. Refresh at nominal 30 Hz when the panel is shown; the timer is stopped for hidden panel and does not refresh when editor is not showing. Invalid reads clear the displayed live state (no fabricated data). Unchanged sequence invalidates after 500 ms of UI time; reopening may briefly display a previously published bin before the timeout if a paused host retains an active stream. The graphic runs on the message thread, no DSP-thread UI calls. No integrated performance benchmark yet; paths still rebuilt in paint, and a full snapshot can copy 512 bins when new data arrives.

## Validation

Final Linux Release suite under Xvfb: 156 tests/subtests, 26445 checks passed, 0 failed, 0 skipped. Official EBU: 64/64 WAVs, 118 comparisons, 0 numerical failures, 0 missing and 0 invalid. The preliminary run passed 156/26343, then units, warning and representative render fixture were refined and host-to-GUI attachment checks added. See final logs, not preliminary logs, for final result.

New off-screen tests: OFF excludes experimental UI; both processor constructors IIR and FIR; navigate to/from existing views; every per-band parameter and global mix/bypass from UI to APVTS; reverse host-to-UI checks for eight sliders and detector per band; cutoff exposure and updates for IIR; bounds at 880x560, 1000x580, 1400x800, 1800x1100; full live 512-bin history from 5.5 seconds of deterministic three-tone programme with varying amplitude; render snapshots at 880x560 and 1400x800; release invalidates displayed telemetry. Actual PNGs included. Main left-hand peak meters show -inf in the offscreen captures because their normal display timer is not driven in this fixture; the multiband data is real. Off-screen tests are not DAW interaction tests, real-time scheduling or a comprehensive accessibility or screenshot-pixel regression. No new whole-plugin sanitizer run. Existing compiler warnings may remain.

## Reproduction

Apply one patch (incremental on exact 7.3h1 or cumulative on f9d9447) from repository root. The patches were checked in a local changed-file baseline repo, and applying either reproduced exactly the candidate changed-file tree. Build with JUCE 8.0.8, GCC 14.2, CMake/Ninja:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSYNTHCAT_JUCE_DIR=/path/to/JUCE -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=OFF
cmake --build build --target SynthCatTests SynthCatMasteringToolkit_VST3 --parallel 2
SYNTHCAT_EBU_TEST_DIR=/path/to/ebu-wavs SYNTHCAT_SCREENSHOT_DIR=/path/to/screenshots xvfb-run -a build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
# Experimental VST3 factory options: IIR or FIR, never both in the same build.
cmake -S . -B build -DSYNTHCAT_EXPERIMENTAL_MULTIBAND=IIR
cmake --build build --target SynthCatMasteringToolkit_VST3 --parallel 2
```

Next: integrated DSP/UI performance benchmarking (closed vs visible, one/multiple instances, small buffers, multiple rates, fixed/automated controls, p99/deadline misses), visual polish, Windows/DAW/PDC validation. No installed release or host-tested binary is distributed here.

VST3 Linux Release wrappers: IIR, FIR and OFF all successfully linked; hashes and logs included. Build option restored to OFF. No host-loading test was executed.
