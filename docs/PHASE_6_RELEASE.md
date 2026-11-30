# Phase 6 — v0.6.0 integration candidate

Date: 2026-11-30. Base main v0.5.0 at 71e3bef65cb99b8be83778877ca65c236117c62a. Private review only; no tag, public release or merge. This increment changes version metadata and documentation, not runtime DSP, IDs or state format.

## Scope
- 8x separate detector, six warm interpolated lookahead anchors, gain envelope and finite-FIR output guard.
- Seven new parameters: limiter_bypass, limiter_drive, limiter_output_trim, limiter_ceiling, limiter_release, limiter_stereo_link, limiter_lookahead. Existing output_gain becomes pre-limiter gain in UI; stable IDs and state v3 unchanged.
- Fixed total latency 1416 + round(0.020 × Fs); 2298/2376/3180/3336/4944/5256 samples for 44.1/48/88.2/96/176.4/192 kHz. Warm bypass default; trim remains on local bypass; global bypass is aligned unity. Monitor audition after metering/guard.
- Actual pre-monitor output peak/GR history, 1/3/10 s graph, freeze, true peak hold from existing meter, eight response presets and Custom.

## Evidence
- [Linux audit #12](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46483101624), 5631694, all standalone and sanitizer steps passed. Later GUI raster/test/docs/CI changes, not DSP implementation changes.
- [Windows audit #5](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46498921603), 305e9e0, 24194 checks passed, zero failures, one allowed EBU skip. VST3 and actual editor screenshots reviewed.
- Build #51 (run 46503016290, commit 283934e649f77cf503c16b34003ccd8b248dcd34): Windows Release 132 registered tests, 24194 checks passed; Debug CRT 132 registered tests, 24195 checks passed, full MSVC CRT allocation hook coverage. Zero failures; one allowed missing external EBU fixture in each suite. Python EBU preparer 6 tests passed; original-file job skipped by design. VST3 artifact 15420215757; editor captures 15419923866. These are pre-version results, not tests of the v0.6.0 candidate.
- Owner screenshots show FL Studio master insert v0.5.0 / 305e9e0f746d, active Smooth, -1 dBTP ceiling, -1.2 dBTP measured hold, 2298 samples reported. Partial host smoke only; not independent peak measurement or measured PDC.

## Gate
- [x] Feature scope implemented; independent DSP, sanitizer and focused Windows suites pass.
- [x] Pre-version full Windows Release and Debug CRT, Python preparer, VST3 artifact.
- [x] Offscreen screenshots and initial FL Studio smoke.
- [x] Version candidate metadata and documentation.
- [ ] Versioned candidate CI and artifact provenance review.
- [ ] DAW automation, export, PDC, CPU, listening and additional host checks; external EBU fixture validation when available. Any deferral requires explicit documented review.
- [ ] Owner approval to merge; record merge SHA and only then branch for Phase 7.

No universal continuous true-peak bound, codec compliance, zero latency, certification or hard-real-time performance claim. Full plugin sanitizer and cross-host coverage remain open. See [validation gate](PHASE_6_VALIDATION_GATE.md) and [technical debt](TECHNICAL_DEBT.md).
