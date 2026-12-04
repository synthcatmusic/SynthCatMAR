# Phase 8.11e6 — combined native rendering validation

Linux x86-64, Debian 13.3, GCC 14.2, JUCE 8.0.8, Release. Reconstructed owner-provided source archive with published test changes; headless mixed benchmark and CMake blobs match 6955182a731ac89348e14d030ff82f5002e65a3c and c5716cc3c2e05c0e9fdfe311fcb1b1e08e7ebf47. Full headless CTest: 43/43 pass, zero failures, 7.25 s, three concurrent jobs. Capture lifecycle: another 30 consecutive passes during native build; earlier intermittent failure remains unexplained.

Native shared-code archive and EQPanelRenderTests compiled from scratch. Focused runner linked against the archive with Xvfb (not full SynthCatTests). Initial combined test rejected the inherited preset: earlier inspector tests intentionally leave routing/adaptive controls incompatible with spectral nodes. Independent neutral fixture with 8 static / 8 dynamic / 8 spectral bands, FFT 8192, 48 kHz stereo; validated preset before loading. No product code change. First corrected native run: 890 passed, 0 failed, paint mean/P95/P99/max 8.699/10.357/30.052/42.001 ms, refresh mean 0.173 ms. Then added telemetry-coverage and over-budget logging; exact final test blob d02e2319c81eccf62676a1961c1191524cc94077 (8eddd6b). Three consecutive focused runs: 18 sections, 891 passes each, zero failures and skips. All 120 frames in each run had effective response, selected spectral detail and programme spectrum available.

| Run | Paint mean ms | P95 ms | P99 ms | Max ms | Refresh mean ms | Paint calls > 16.6667 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 8.022 | 9.907 | 14.445 | 29.864 | 0.134 | 1/120 |
| 2 | 7.821 | 9.403 | 18.744 | 20.064 | 0.163 | 2/120 |
| 3 | 7.750 | 10.266 | 19.631 | 27.609 | 0.164 | 2/120 |

355/360 measured mixed paint calls within budget (98.61%). This is not a displayed-frame rate or end-to-end render budget: offscreen snapshots with deterministic audio feed and explicit refresh calls, not real DAW scheduling or presentation. Occasional outliers persist. No performance threshold relaxed; timings remain informational. Native functional mixed validation passes; sustained 60 FPS not established. Windows preview, full native suite and real-host validation remain pending. No new Actions requested, no product source changes, no merge or release.

## Windows preview request

2026-12-04: request the existing focused Windows Release workflow using the `[fineq-preview]` push marker. Run native tests before packaging the VST3; keep the debug CRT and unrelated jobs deferred. This is a preview gate, not a release or a merge. Official external EBU corpus validation remains separate.
