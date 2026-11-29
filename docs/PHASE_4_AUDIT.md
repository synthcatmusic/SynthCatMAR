# Phase 1–4 integration audit — 2026-11-29

## Baseline and evidence
Branch feature/phase-4, base be8b8477ffcdfa9445dc969008b73f8a3c299d0d, main ba4bfa7c2bb3e434344add41b49f74549d0d0ed3. Build #23 Release 102 tests / 4041 checks, Debug CRT 102 / 4042; no failures, one explicitly allowed external EBU omission per suite. EBU archive-preparer passed. Owner confirmed Build #22 eight audition checks and Build #23 persistence in FL Studio. No REAPER/Ableton validation in this audit. No merge or version bump.

Independent local reproduction in GCC 14.2.0: verified Git blob hashes of all ten LoudnessMeter/TruePeakInterpolator headers and translation units and EbuCases.h against baseline, extracted identical copies from owner archive, used the existing standalone EBU harness (JUCE assertions/string helpers adapted, no VST3 integration). Original owner EBU v5 ZIP SHA-256 9cc500b4df83f7c21855c74dce795ef5209a752bf884253ae57d0ce512efb062. 64 WAV, 118 comparisons, 0 failures; six other corpus files not in harness scope. CSV delivered to owner; no EBU material committed. This verifies the current metering algorithm for these fixtures, not certification or arbitrary-signal accuracy.

## Findings and changes
- **High, latent memory safety (phase 2):** addModule relied on debug assertions; a 17th module would cause an out-of-range activeOrder access and a 64-bit shift by 64 during order application. Null modules, duplicate/malformed IDs, invalid anchors and late registration were not rejected in Release. Guard now returns -1 before changing the chain. Added regression at full capacity and with malformed input. API remains configuration-only, not safe to call concurrently with prepare/audio; no live module addition. Regression pending full Windows CI.
- **Medium, excessive snapshot copying (phase 4):** every frame copied all 32768-point arrays, even when N=1024, plus GUI reads. At 192 kHz and 1024 FFT, 375 publications/s meant approximately 197 MB/s of spectral payload copy on the publisher alone (524320 bytes/frame), excluding scopes and reader. Active spectral copy now 16416 bytes/frame, about 6.16 MB/s, 96.9% fewer spectral bytes (not measured total CPU/memory bandwidth). Heap reservation unchanged. Only active bins/points copied; invalid metadata cleared. TripleBuffer ownership and existing read semantics unchanged. New test covers sizes, active/inactive bins, invalid frames, 3000 concurrent publications, final-frame delivery and reuse of a new output buffer. GCC Release, ASan/UBSan and TSan runs each passed 10 checks, no diagnostics. Uploaded frame/transfer-test and mailbox blob hashes verified against locally tested sources. Full processor/GUI integration pending CI.
- **Medium, hidden drops:** footer formerly displayed only the most recently published frame's drop count, which could miss a dropped tail with no subsequent complete frame. Now uses live atomic capture counter; snapshot counter remains used for history continuity. Host verification pending.
- **Low, stale timeout:** fixed 500 ms could blank large-FFT display during scheduling jitter. New timeout max(500 ms, 100 ms + N/fs in ms), i.e. at least two half-window hops plus 100 ms. Still intentionally goes stale when audio stops. GUI validation pending.
- **Medium, optional worker startup:** allocation failure in workspace/capture prepare previously escaped the optional analysis path. Catch std::bad_alloc in worker prepare alongside thread-start failure; audio path continues with invalid analysis. Constructor-wide allocation failure and host resource exhaustion cannot be guaranteed recoverable. No fault injection performed.
- **Precision, FFT edge limitation:** direct DFT comparison at 144 configurations (six rates 44.1/48/88.2/96/176.4/192 kHz x six lengths x four windows), five selected bins including DC and Nyquist, plus prepare/analyse/frequency checks, 1152 checks, zero failures, maximum absolute difference 3.54206e-12 dB. The reference computes the same windowed transform via direct sums rather than FFT. It does NOT prove arbitrary-signal amplitude accuracy. At the first Blackman-Harris bin, 0.5 peak sine/cosine phases gave -1.90467 / +1.5612 dB relative to true sinusoidal amplitude because the conjugate negative-frequency image overlaps the window response; near Nyquist analogous. No artificial compensation. Coherent gain corrects isolated bin-centred tones away from edges; off-bin leakage/scalloping and finite frequency resolution are inherent. No PSD or calibrated band-level claim.
- **Precision, inherited loudness/TP:** near-Nyquist True Peak residual -1.385 dB in prior sweep; >=192 kHz uses sample peak. Final FIR tail may be unmeasured without flushing when measuring finite files. Do not promise true-peak ceiling before Phase 6. Exact gate reserve 65536 distinct energies (~109 minutes at 10 blocks/s if every block distinct), pooled after exhaustion with warning; LRA still histogram-quantized; mono/stereo only. No change to validated meter algorithm in this patch.
- **State and integration:** state v3 preferences validate known fields and default older states; no automation ID changes. Monitor excluded from saved state and host-declared offline path resets immediately. Real-time exports and host-specific bypass/prepare behavior are not universally detectable. Preferences read from multiple atomics can reflect adjacent UI changes during a concurrent save; no DSP or memory safety effect, but no transactional guarantee across all fields. Host lifecycle assumes quiescent audio for prepare/release; SPSC mailbox has one writer and one GUI reader. Additional concurrent editor/host lifecycle stress is pending. Reorder fades through dry signal and may be audible with later effects.
- **Security scope:** private repository, no new dependencies/network path, no new redistribution. Not a complete third-party dependency vulnerability scan or hostile host/XML fuzzing audit. JUCE 8.0.8 remains pinned. No claim of comprehensive security clearance.

## Performance probe
GCC -O3 standalone four FFTs on this Linux container, median of seven batches of 16 frames (not full plugin CPU; no smoothing, capture, rendering, metering or host). Results:
| N | us / four transforms | estimated core % 48 kHz | estimated core % 192 kHz |
|---:|---:|---:|---:|
|1024|86.493|0.811|3.243|
|2048|177.214|0.831|3.323|
|4096|362.233|0.849|3.396|
|8192|800.023|0.938|3.750|
|16384|1721.572|1.009|4.035|
|32768|3751.969|1.099|4.397|

Storage remains bounded but relatively large: roughly 0.54 MB per frame, four frames in assembler/mailbox, ~1.57 MB capture at 65536 x 24 bytes, ~1.05 MB sample/average arrays, FFT workspace vectors plus the inherited 4.2 MB gate. These are structural estimates, not measured RSS. GUI octave smoothing rebuilds power trees each paint, potentially expensive at maximum size/BOTH; no measured full GUI CPU, multi-instance RAM or Windows real-time deadline yet. Worker currently runs even with hidden editor and during offline renders; optimize scheduling only with explicit analysis semantics. Report drops, don't claim hard real-time guarantee.

## Reproduce
From repo root:
```sh
g++ -std=c++17 -O3 tools/reference/phase4_audit_probe.cpp -o phase4-probe
./phase4-probe
g++ -std=c++17 -O3 -pthread -DSYNTHCAT_TRANSFER_STANDALONE Source/Tests/AnalysisFrameTransferTests.cpp -o transfer
./transfer
g++ -std=c++17 -O1 -g -pthread -fsanitize=address,undefined -DSYNTHCAT_TRANSFER_STANDALONE Source/Tests/AnalysisFrameTransferTests.cpp -o transfer-san
./transfer-san
g++ -std=c++17 -O1 -g -pthread -fsanitize=thread -DSYNTHCAT_TRANSFER_STANDALONE Source/Tests/AnalysisFrameTransferTests.cpp -o transfer-tsan
./transfer-tsan
```
Timing is environment-dependent. Do not compare these numbers directly to DAW CPU indicators.

## Release gate
Run complete Windows Release/Debug CRT CI, inspect all new regressions and render artifacts; test FFT 1024/32768 at different rates, BOTH and octave smoothing, drop reporting, reloading legacy/current state, audition and export, editor reopening, multiple instances and measured CPU/RAM on Windows. Full plugin build and sanitizers across JUCE and all paths not run in this container; local sanitizer coverage is restricted to snapshot transfer. Original external EBU Windows job remains separate. Only after review/validation should v0.4.0 be assigned; owner approval required to merge main.

## Follow-up — Build #24
Build #24 ([run 46289622611](https://github.com/synthcatmusic/SynthCatMasteringToolkit/actions/runs/46289622611), commit `62f4b71e2d35a6790aab36e0d83b8d99ce4c4a07`, 2026-11-29) passed Windows x64 Release (104 tests, 4081 checks, 0 failures, 1 allowed external EBU omission) and Debug CRT (104 tests, 4082 checks, 0 failures, 1 allowed external EBU omission). Release allocation tracking is partial (operator new only); Debug uses the CRT allocation hook. The Python archive preparer passed six tests. The official-file Windows job was skipped by design. The owner reported successful FL Studio operation and supplied a screenshot bearing the audited build revision, with live spectrum and zero reported drops. The earlier audition and preference checks were owner-reported on Builds #22 and #23 respectively. This is baseline evidence, not execution of the new version-bump commit.
This closes the ordinary CI portion of the release gate for the audited commit. It does not establish all-rate host profiling, multi-instance resource bounds, full-plugin sanitizers, or universal export safety. Those items remain explicit follow-up debt; the version-bump candidate and merge are subject to review. Historical audit text above is retained.
