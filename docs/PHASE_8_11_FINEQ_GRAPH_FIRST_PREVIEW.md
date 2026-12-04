# FineQ Preview — Graph-first consolidation (after Build #80)

Candidate based on 4f1df82, with eight post-Build-80 increments:
- graph-first optional inspector; floating island, contextual placement and mode-specific range/depth
- selectable vertical gain range
- individual stationary response fills, dynamic range endpoints and selected frozen applied-gain preview
- selected spectral node's completed-frame per-bin attenuation.

Preflight: existing reconstructed local headless build rerun, 36/36 CTest executables PASS, 0 failures (8.30 s, two jobs). Core spectral telemetry headers, graph/model/layout headers and headless CMake hashes checked against the committed versions. Not a fresh full checkout or JUCE build. Native GUI code reviewed; no local JUCE source available. This consolidation also immediately cancels the detail request on explicit deselection, refreshes the request when Spectral cuts is toggled, and adds a selected-spectral screenshot and view-only toggle assertions to the native regression. These native changes have not been compiled locally.

Focused Windows Release workflow requested via [fineq-preview]; existing workflow builds native tests, captures screenshots and builds/packages the preview VST3 only after tests pass. Debug CRT, separate EBU and unrelated jobs excluded for budget. No claim of successful native build, real DAW usability or performance until verified. EBU corpus may be the one expected allowed skip; do not treat skip as official compliance.

## Manual DAW checklist after successful artifact
- Install only the preview VST3; keep previous known-good artifact.
- Open EQ tab, resize at minimum and maximum, verify presets, advanced drawer, controls and powered by FineQ branding.
- Float button, select/deselect, drag header/pin, double-click unpin, switch Static/Dynamic/Spectral; inspect Frequency/Gain/Q/Range/Depth and numeric input.
- Check scale choices, zoom/pan, creation and multi-node drag; no changes to sound when only switching view.
- Check individual fill, configured dynamic endpoint, applied-gain preview and actual selected spectral detail with sustained signal. Test switching between two spectral nodes and disabling cuts.
- Try latency reserve Preset-ready and existing presets; observe stability, audible edit delay and graphical delay separately. No universal real-time guarantee, and no responsiveness claim based on headless tests.
- Measure 24-band graphic and selected-detail overhead, then decide next responsiveness and contextual inspector work.

Main must remain untouched. No release or merge.