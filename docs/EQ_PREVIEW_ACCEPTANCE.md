# EQ Preview — acceptance protocol (not yet executed)

## Build and identity gate

- Use a clean extracted source directory, JUCE 8.0.8, VS 2022 x64, CMake >= 3.22. Run `scripts/build_eq_preview_windows.bat`; optional `SYNTHCAT_JUCE_DIR` points to the extracted JUCE source. A successful script run must configure automatic EQ, run the full native suite with unexpected skips treated as failures, then build VST3. The only permitted skip without the official corpus is missing EBU files; record it as unverified, never certified. Run Debug CRT separately before release to exercise the existing allocation tests. Record compiler, commit or archive checksum, build logs, test summary and screenshot paths. Do not install an artifact after a failed build.
- Preview label should show `v0.7.1-EQ Preview`; expected factory has 902 parameters, EQ module initially bypassed, default minimum budget and multiband bypassed. The same product, manufacturer and plugin codes intentionally preserve compatibility; the preview and stable version are not independent VST3 identities. Close all hosts, back up the existing bundle outside scanned folders and test copies of projects. Never replace the stable bundle or publish the candidate automatically. Roll back by restoring the original bundle and rescanning. Do not save an original production session with the preview.
- Inspect moduleinfo.json and enumerate the host parameters. Compare stable IDs and saved project recall with v0.7.1. Run EQIdentityTests on all 16 factory layouts; the source-level audit alone does not establish host compatibility.

## Host matrix (record host/version, OS, sample rate, buffer, preset and outcome)

| Gate | Procedure / acceptance criteria |
|---|---|
| Scan and instantiate | FL Studio and REAPER on Windows 11; scan without errors; open/close editor repeatedly; verify routing, tab, 24 bands and inspector. No crash/hang; stable modules still accessible. |
| Default neutrality | Use matched input and output gain, bypass other processing, compare EQ bypass and neutral EQ. Render and align by reported total latency; residual should be at floating-point noise, investigate any systematic difference. |
| Static response | Measure sine/impulse for Bell -12 dB at 1 kHz, shelves, cuts and L/R/M/S routing; compare to the validated reference for the selected mode and rate, including finite FIR resolution rather than ideal curve. |
| Phase / PDC | With 4096 samples reserved at prepare, verify live Minimum -> Linear Low and back without changing reported total delay. Compare an aligned dry track and wet track with neutral filters, local/global bypass, module reorder, variable block sizes and offline render. Include 44.1/48/96/192 kHz and 64/256/1024 sample buffers where available. |
| Incompatible request | With 4096 reserved, request Linear High + spectral FFT2048 (11008 samples with partition 256, overlap4). UI must show Needs Prepare and retain previous bank and PDC. Request compatible settings again; verify recovery. For new budget, explicitly reprepare/reinstantiate with saved settings; transport stop/start alone may not cause prepareToPlay. |
| Dynamics and sidechain | Use separate kick/key and programme signals; confirm external key does not leak into programme, pre/internal sources work, dynamic gain responds, and source changes preserve timing. Test mono/stereo and absent external bus. |
| Spectrum | Compare known tone and two-tone input/wet output; verify aligned traces, attenuation and distinct dBFS/dB axes. Test Off, tab hide/show and editor close/reopen; no stale traces or audio interruption. |
| State | Save/reopen project copies including legacy/no-EQ, all EQ controls, phase, latency budget, dynamic and spectral regions, ordering and bypass. Check incompatible preset while already prepared, then recover. Verify ratio text (`4:1`) and numeric value after recall. |
| GUI | Capture 880x560, 1000x580, 1400x800. Drag nodes and use every inspector page. Check clipping, labels, legibility, gesture completion and resize; record input latency and actual FPS, not just timer frequency. |
| Stress | Loop a representative stereo mix; exercise 24 static, 24 dynamic, then high FIR/spectral configurations within the budget. Log CPU, audio dropouts, callback timing, render performance and memory with editor closed/open and analyser on/off. Include rapid edits and transitions; do not infer real-time safety from p99 alone. |
| Compatibility | Test sidechain compressor/multiband, loudness/true peak, saturation, limiter, signal chain reorder and previous presets. Verify no regressions relative to v0.7.1. |

Use the existing synthetic tests and official EBU corpus when available; do not distribute restricted fixtures. Record actual measured outcomes separately from owner reports. A first successful Windows build is not release acceptance. Do not merge main or publish a release without owner approval.
