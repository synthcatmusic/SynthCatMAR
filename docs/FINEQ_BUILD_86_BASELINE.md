# FineQ — Build #86 validated development baseline

## Immutable reference

- Source commit: `32e771dfab482b72e8aaaeb175532cba795f770e`, branch `feature/phase-8`.
- Host metadata remains v0.7.1-EQ Preview; this is a validated development checkpoint, not a public release or a completed Phase 8.
- [Windows Release Build #86](https://github.com/synthcatmusic/SynthCatMAR/actions/runs/47444753725), 2026-12-04 UTC: PASS, exit 0.
- JUCE 8.0.8 / VS 2022 x64; automatic EQ and selectable multiband. 264 registered test sections, 494,122 successful checks, zero failures, one permitted skip (external official EBU corpus unavailable). Debug CRT and separate EBU workflow not executed in this focused run.
- Owner reported on 2026-12-05 local time that the build works smoothly in FL Studio. This is owner-reported acceptance of the tested preview, not an independently witnessed or exhaustively logged DAW matrix. No new REAPER/Ableton qualification or measured live frame-rate claim.
- Build #85 (56062c9) resolved Build #84's 22 failing checks: host mapping 45/45, A/B and presets 81/81, hybrid recall 8/8. Build #86 adds 43/43 editor-size checks.

## Reproducible artifacts

These are CI archive digests, not individual VST3 binary hashes. Artifacts expire under GitHub retention; the source commit remains the reference.

| Artifact | SHA256 |
| --- | --- |
| [FineQ-Preview-VST3-win64 (MAR integrated preview)](https://github.com/synthcatmusic/SynthCatMAR/actions/runs/47444753725/artifacts/15899796970) | 29a5816e7ed0a850b56ed704b82d7b5dd19706a6c4d0432e7704423733f1b528 |
| [Editor screenshots](https://github.com/synthcatmusic/SynthCatMAR/actions/runs/47444753725/artifacts/15899871848) | 54d613895823e54cd588411ffffd979e0e0ebadf3fdf4b96dd2609801096e912 |
| [Release tests](https://github.com/synthcatmusic/SynthCatMAR/actions/runs/47444753725/artifacts/15899194539) | 9e9a4cf131c3dd8f592caf2cd38445ff331ec1bb12dacd272cbb17649012b1f5 |

## Implemented scope

- 24 stable slots; ten filter shapes; static, dynamic and unified parametric spectral modes; stereo, L/R and M/S where supported; Minimum, experimental Analog and Linear phase.
- Dynamic threshold/range, ratio, knee, attack/release, Peak/RMS, Auto Threshold/Timing and internal/pre/external detector routing. Spectral masks are smooth and attenuation-only, with shape/routing constraints; linked stereo parametric nodes, legacy regions retained for compatibility.
- Interactive graph creation/selection, multiselect and grouped drag, zoom/pan, contextual floating island, band audition, Spectrum Grab, EQ Sketch, advanced inspector, aligned analyzer and live response telemetry. Smaller floating knobs and drag-over opacity in latest preview.
- EQ Match via captured programme/reference and additive fit in supported Minimum phase conditions; measured RMS Auto Gain, not LUFS matching; no reference file import.
- 212 original factory presets, stable IDs 1–204, eight Hybrid EQ recipes appended; 64 dynamic recipes, 39 spectral-node recipes, one legacy unlinked region retained. 31 prior spectral recipes migrated to smooth nodes; no equivalent-sound claim. Personal presets/project snapshots are not rewritten.
- Preset search/navigation, favourites, A/B and copy, versioned state including applied EQ Auto Gain. Global editor-session Undo/Redo, host gestures and right-click host menu with safe fallback.
- Full automatic-EQ/selectable MAR factory: 927 parameters, 925 automatable (two prepare-only latency policies excluded). Control-rate coalescing; no sample-accurate or every-intermediate-value guarantee.
- Last tab and logical dimensions retained per live instance. Default 1000x580, range 880x560 to 1800x1100. Not serialized into DAW projects.

## Remaining gates

- Official EBU fixtures and Debug CRT for this revision, complete native/host compatibility and state migration, REAPER/Ableton, extreme CPU/latency/automation stress, actual frame cadence and reference capture lifecycle under load.
- Explicit reserve: preset-ready EQ delay 12000 samples; lower reserves can reject structural requests. Do not equate PDC with low latency. No universal realtime guarantees, no arbitrary-signal peak guarantees.
- Phase 8.13 instance manager/collision visualization and 8.14 formal audit remain open. No implicit default enablement, version bump, main merge, public tag or release.
- Standalone FineQ has a separate validation gate: sharing the source does not transfer host certification.

Historical phase documents retain their as-of-revision results; this record supersedes their status only for the specific gates listed above. See [next work](FINEQ_STANDALONE_AND_MAR_NEXT.md).
