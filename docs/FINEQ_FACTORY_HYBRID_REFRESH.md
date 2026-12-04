# FineQ — adaptive dynamic and Hybrid EQ factory refresh

Baseline 9ecbbdb. Audit of all 204 factory recipes identified 56 with 64 conventional dynamic bands (62 cuts / 2 boosts), 1 Auto Threshold, 1 Auto Timing, 1 RMS detector, 2 external keys and 1 pre-chain key. No conventional dynamic + parametric spectral recipe existed. Changes are factory recipe data only; no DSP, host IDs, preset file format, PRODUCT_NAME or latency policy changes. Old projects and personal presets are not rewritten.

## Refined existing recipes
Stable public factory IDs (1-based):
- 27 Low mid adaptive control: Auto Threshold + RMS.
- 119 Tom ring adaptive: Auto Threshold, retain peak measurement.
- 155 Low shelf adaptive cut: Auto Threshold + RMS.
- 156 High shelf adaptive cut: Auto Threshold, retain peak measurement.
- 160 Slow tonal leveling: RMS, fixed threshold.
- 164 Adaptive brightness: retain Auto Threshold, add Auto Timing.
- 169 Four-zone adaptive contour: independent Auto Threshold in all four bands, RMS on the first two low-frequency bands, peak on the upper two, retain manual timing.
- Dual de-esser: reviewed but retained the original two manual thresholds, 2 ms attack and 80/75 ms release; no unsupported listening-based optimization.

All 204 prior names, categories, IDs and conventional/spectral geometry statements identical by source comparison, only the seven listed recipe blocks changed. Existing range, threshold, ratio, attack, release, source and phase values preserved; turning on Auto Threshold changes effective threshold because the learner uses a 2 s gated baseline +6 dB, with about 100 ms acquisition. A constant tone may not trigger a learned threshold. Auto Timing is the existing bounded depth-dependent coefficient interpolation, not a new DSP algorithm. RMS measures local band detector power, not LUFS. Fixed-threshold presets retained for deliberate level-dependent tasks and external keys.

## New appended category Hybrid EQ
205 Mastering Intelligent Polish; 206 Vocal Adaptive Clarity; 207 Transparent Resonance Control; 208 Orchestral Refinement; 209 EDM Mastering Control; 210 Natural Acoustic Balance; 211 Adaptive De-Harsh; 212 Spectral & Dynamic De-Esser. All are original starting-point recipes in Minimum Phase, stereo-linked and mono compatible; each contains static, dynamic and spectral-node bands. EDM uses two dynamic bands, the others one. No legacy spectral regions enabled. The last preset deliberately uses a fixed-threshold de-esser. Spectral masks are the existing smooth Bell envelope. Cut depths and frequency zones are intentionally moderate; combined gain reduction is not guaranteed to equal one band's maximum. Audition with real programme before final voicing.

New totals: 212 recipes, 64 dynamic recipes/73 bands (71 cuts, 2 boosts), 39 spectral-node recipes/44 nodes, 8 hybrid recipes, one legacy unlinked region retained. 16 Auto Threshold, 3 Auto Timing, 11 RMS dynamic bands. Existing factory IDs/favourites remain stable; new IDs 205–212 appended.

## Actual local validation
Existing exact checkout of the factory catalogue and previous spectral regression, locally edited and compared to published Git blobs: catalogue 31d012cd28f633fc5abfc1811d7b80798d13a6a6; spectral regression 7ea0cfd3fe545313efb972dd5abe75d595e1a833; dynamic regression 333c279b56b1d7384f20da2672f110d52d1e9193. GCC C++17 -O2 strict warnings: 345005 dynamic checks and 8042 spectral checks PASS. Both recompiled -O0 -g ASan/UBSan with leak detection, halt on error: same 353047 combined checks PASS. Dynamic tests check decoded controls, learned threshold and bounded signed target with synthetic detector-domain levels at 44.1/48/96 kHz; they do not prove subjective musical quality. Spectral regression verifies half-depth geometry and latency budget at six sample rates. Actual AutomaticEQHostController factory smoke: 212 unique names, 1197 prepared configurations, 75 expected mono rejections, 23563008 finite output samples, maximum absolute output 0.244546 on test signal, 0 failures. This is a finite synthetic signal smoke, not an all-signals peak guarantee. CMake registers both regressions.

Native preset manager test updated for 212 entries, favourite IDs and Hybrid category filter; load ID 205 in a fresh preset-ready processor and assert adaptive/RMS/node controls and unchanged PDC. Native test changes not compiled/executed in this turn. Full native/CTest, Windows and listening acceptance remain pending, including earlier host-context-menu/editor recall/island changes. No Actions requested, no main merge.
