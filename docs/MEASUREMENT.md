# Loudness, peak and clipping measurement (Phase 3 DSP, retained in v0.4.0)

The Linux suite compares synthetic signals with the EBU tolerances and an independent reference. The [transition audit](PHASE_3_AUDIT.md) records the externally reported Windows, FL Studio and official EBU WAV results for the baseline. The [DSP hardening report](PHASE_3_DSP_HARDENING.md) covers the subsequent Linux validation. These are engineering validation results. Formal certification is outside the scope of this project.

## What is measured

| Quantity | Definition | Where it comes from |
|---|---|---|
| Momentary loudness (M) | 400 ms sliding rectangular window, K-weighted, not gated | BS.1770 / EBU Tech 3341 |
| Short-term loudness (S) | 3 s sliding rectangular window, K-weighted, not gated | EBU Tech 3341 |
| Integrated loudness (I) | 400 ms blocks, 75 % overlap (100 ms hop); absolute gate -70 LUFS; relative gate 10 LU below the absolute-gated mean | BS.1770, EBU Tech 3341 |
| Loudness range (LRA) | S every 100 ms; absolute gate -70 LUFS; relative gate 20 LU below the mean power; 95th minus 10th percentile (MATLAB rank rule of Tech 3342) | EBU Tech 3342 |
| Maximum M / S | highest value since reset | EBU Tech 3341 |
| RMS | unweighted; per channel over 400 ms; mean of channel powers over 3 s and since reset. A full-scale sine reads -3.01 dBFS | this project |
| Sample peak | largest `abs(sample)`, held since reset; plus largest in the last 3 s | this project |
| True peak | peak of the interpolated (oversampled) waveform, held since reset (dBTP) | BS.1770 Annex 2 principle |
| Crest factor | sample peak minus RMS (dB): over the last 3 s, and since reset | this project |
| Clip counters | per channel, see below | this project |

LUFS = -0.691 + 10 log10(sum of channel-weighted K-weighted mean squares). **Loudness is never derived from RMS.** K-weighting is the two-stage
BS.1770 filter (head-related high shelf, then the RLB high-pass). Channel weights are 1.0 for every channel (mono counts as one centre channel:
a mono signal on a single channel reads 3.01 LU lower than the same signal on both L and R).

Where it is measured: the **output** of the plugin (after the module chain and the global bypass). The analysis never modifies the audio.

### Clip counters (per channel; threshold = `Over Threshold` control, 0.0 dB by default)
* **Sample over**: a sample with `abs(x)` >= threshold. *Clipped samples* counts them; *clip events* counts runs of consecutive sample overs (a run counts once).
* **Inter-sample (ISP) over**: the interpolated waveform reaches the threshold while the sample itself is below it, i.e. an over a sample-peak meter cannot see.
  *ISP events* counts separate excursions (runs of consecutive true-peak frames), so a sustained over-level signal produces many events (one per half-cycle).
  A sample that is itself over is counted as a clip, not as an ISP over.

## Implementation notes
* **Sample-accurate and block-size independent.** All windows are built from 10 ms slices of per-channel energy; the result is bit-identical for any host block size (tested 1 ... 10000).
* **Fixed memory, no allocation in the audio thread.** Integrated loudness compares linear block energies with the relative gate directly. A preallocated AVL tree stores up to 65,536 distinct exact energies. Subsequent new keys pool at 0.05 LU resolution without losing counts or energy. The readout marks this approximation. LRA keeps its 0.01 LU histogram.
* **Lock-free hand-over to the GUI.** Level snapshots travel through a triple buffer. The history graph samples at 10 Hz and validates each copy against a writer revision. During contention the editor keeps its last coherent graph.
* **Robustness.** NaN, infinity and absurd values are replaced by 0 before reaching the recursive filters; the meter recovers immediately.
* **K-weighting for any sample rate.** The analogue prototype that reproduces the BS.1770 coefficient table at 48 kHz (to 1e-12) is mapped to other rates by the bilinear transform. BS.1770 prints coefficients only for 48 kHz.
* **True peak.** Oversampling remains 4× below 96 kHz, 2× from 96 kHz to below 192 kHz, and 1× from 192 kHz. A Kaiser-windowed sinc (β = 3, 161 / 129 samples of support) reconstructs the fractional phases. The integral phase is the exact delayed sample. Analysis delay is 80 samples at 4× (1.67 ms at 48 kHz) and 64 at 2×. The audio path stays at its existing latency.
* **CPU and memory:** see the paired comparison and measured conditions in the [DSP hardening report](PHASE_3_DSP_HARDENING.md#coste-y-validación).

## Validation results (Linux, g++ 13, Release)

### K-weighting
| Check | Result |
|---|---|
| 48 kHz coefficients vs the table printed in BS.1770 | max difference 9e-16 (test limit 1e-12) |
| Gain at 997 Hz | +0.6910 dB (the origin of the -0.691 offset) |
| 1 kHz stereo sine, -18 dBFS peak (Tech 3341 sec. 2.9) | M = S = I = -17.993 LUFS (limit +-0.1) |
| 1 kHz -23 dBFS stereo sine at 44.1, 48, 88.2, 96, 176.4, 192 kHz | within +-0.05 LU of -23.0 at every rate |

### EBU Tech 3341 / 3342 requirements, **regenerated from the written specification** (all pass at the EBU tolerance)
Cases 1, 2, 3, 4, 5 (M/S/I), 9, 12 (constant S / M), 10.1-10.20 and 13.1-13.20 (maximum S / M of 20 files each), 11 and 14 (20 successive maxima), 15-19 (true peak, +0.2/-0.4 dB), 20-23 (true peak hidden between samples at four decimation offsets; ground truth = peak of the filtered 4x signal itself: meter within 0.001 dB at every offset, while the sample peak was up to 2.5 dB lower), Tech 3342 cases 1-4 (LRA = 10, 5, 20, 15 LU +-1; also with the signal repeated).
**Caveat:** these are *our regenerations*. Cases 20-23 in particular are described only in words, so our construction is an interpretation; cases 6 (5.0 channels, unsupported), 7 and 8 (authentic programmes) and Tech 3342 cases 5 and 6 need the official files.

### Independent numerical reference (`tools/reference/make_golden.py`)
A NumPy/SciPy implementation using the BS.1770 48 kHz coefficient table, all blocks stored with exact thresholds, and a literal port of the Tech 3342 MATLAB code. 90 s two-channel programme signal with level steps from -60 to -15 dBFS:

| Sample rate | integrated | LRA | max M | max S | M and S at 75 s |
|---|---|---|---|---|---|
| 44.1 kHz | < 1e-5 LU | 1.4e-4 LU | < 1e-5 | < 1e-5 | < 1e-5 |
| 48 kHz | < 1e-5 LU | 1.5e-4 LU | < 1e-5 | < 1e-5 | < 1e-5 |
| 96 kHz | < 1e-5 LU | 1.6e-4 LU | < 1e-5 | < 1e-5 | < 1e-5 |
Also compared: RMS (400 ms, 3 s, since reset), 3 s sample peak (< 0.003 dB), mono variant, true peak of four periodic signals vs ideal FFT interpolation (limit 0.03 dB).
For a fixed gated population within the histogram range, each percentile is rounded to a 0.01 LU bin centre. The LRA difference can thus incur up to 0.01 LU error from percentile quantisation alone. A different gated population can have a larger effect.

### Third-party cross-check: pyloudnorm
pyloudnorm reads **0.02 - 0.05 LU higher** than this meter (0.046 / 0.042 / 0.021 LU at 44.1 / 48 / 96 kHz). Reason, measured in `tools/reference/kweight_check.py`: its RLB high-pass is designed with a different gain normalisation and deviates by up to 0.04 dB from the BS.1770 coefficient table, which this meter reproduces exactly. It is therefore only used as a loose (0.06 LU) sanity check, not as a reference.

### Robustness / safety
Bit-identical results for block sizes 1 ... 10000; reset returns the meter to the state of a new one (bit-exact); NaN/Inf recovery; one hour of -23 dBFS tone stays at -23.0 LUFS with elapsed time 3600 s; the history ring wraps correctly after 11 minutes; zero heap allocations in `process()` (Linux: full coverage; see `ALLOCATION_TRACKING.md` for Windows); two-thread stress test of the lock-free snapshot (no torn or reordered values).
Mutation check: five deliberate faults (no absolute gate, wrong LRA percentile, wrong RLB frequency, -0.45 dB interpolator gain, doubled clip threshold) made 19 tests fail.

## Official EBU test files
The manually dispatched EBU job resolves the v5 ZIP from the EBU publication, verifies its pinned SHA-256, and stages WAVs in the runner's temporary directory. Ordinary push/PR CI exercises the archive preparer with synthetic fixtures and uploads editor screenshots independently of corpus availability. The external job is not run automatically and must not be interpreted as a pass. A manually requested EBU validation fails on any download, integrity, corpus or measurement error. GitHub-hosted runners returned HTTP 403 (run 46210694414); no change to the remote server is claimed. Use a legitimately obtained local ZIP if automated access is denied. The ZIP and WAVs are external fixtures, never committed or uploaded as artifacts. [EBU loudness test set](https://tech.ebu.ch/publications/ebu_loudness_test_set)

```bash
python3 scripts/prepare_ebu_test_set.py --output build/ebu-test-set
# To validate and stage a ZIP already obtained from the EBU:
# python3 scripts/prepare_ebu_test_set.py --archive /path/to/ebu-v5.zip --output build/ebu-test-set
SYNTHCAT_EBU_TEST_DIR="$PWD/build/ebu-test-set" \
  build/Source/Tests/SynthCatTests_artefacts/Release/SynthCatTests --fail-on-skip
```

The harness expects 64 WAVs and evaluates 118 comparisons across Tech 3341 cases 1–5 and 7–23, and Tech 3342 cases 1–6. Two original WAVs each cover cases from both documents. Missing, unreadable or ambiguous matches fail when an input folder is supplied. The suite also round-trips 64 synthetic WAVs through the loader to test the harness itself. These regenerated signals are separate from the official material.

## Limitations (read before relying on a number)
1. Mono and stereo only. No 5.1 / 22.2 weighting, no LFE exclusion (BS.1770 Annex 1 multichannel layouts and Annexes 3-4 are not implemented). I could not verify in this session exactly what BS.1770-5 changed relative to BS.1770-4 for the mono/stereo algorithm; the implementation follows the method that EBU Tech 3341 / 3342 specify, which is what the validation above tests. This is **not** a certified BS.1770-5 implementation.
2. Windows/MSVC and FL Studio results for v0.3.0 were reported externally. REAPER and Ableton Live remain untested.
3. The audit instance could exercise the harness with synthetic WAVs. The original-corpus result came from the independent audit. ITU-R BS.2217 material remains unevaluated.
4. M and S are evaluated at 10 ms slice boundaries (the window end is quantised to 10 ms); gating blocks sit on a 100 ms grid starting at the reset. Results can differ from a meter with another block phase by the usual block-alignment effect. The passing test cases establish the observed tolerance only for those cases.
5. Integrated loudness remains unquantised until the distinct-energy budget is exhausted, at least about 109 minutes at 10 gating blocks per second. Thereafter the display marks pooled data as approximate. LRA retains its histogram gate and saturation near +40 LUFS. Small errors on the reference programme do not bound errors where a histogram changes gate membership.
6. LRA needs 3 s to start and is flagged "settling" for the first 60 s (Tech 3341 sec. 2.4); on very short material it is not meaningful.
7. The filter maintained <= 0.03 dB error on the four existing periodic reference signals. The original 48 kHz near-Nyquist probe now reads about 0.189 dB low. A band even closer to Nyquist still read up to 1.385 dB low in the phase sweep. At >= 192 kHz the meter reports the sample peak. A quarter-rate sine with a 45° phase then reads about 3.010 dB below the analytical peak.
8. Loudness measures the master before temporary Mid/Side audition, including the 20 ms global-bypass crossfade and any routing transition. In Stereo this is the normal output; during audition the audible output differs from the meters.
9. Measurement runs whenever the host calls the plugin. Hosts that process while stopped feed silence (ignored by the gates); use `Auto-Reset On Play` or the RESET button to restart.
10. Sample rates other than 44.1 ... 192 kHz are untested (slices are rounded to whole samples).

## Phase 4 follow-up
The independent original-corpus audit was repeated for the identical ten meter source files at Build #24: 64 WAV, 118 comparisons, zero failures. See [Phase 4 audit](PHASE_4_AUDIT.md). The regular Windows suite passed with the allowed external fixture omission; the official-file Windows job remains separate. These results are not formal certification. FFT/stereo definitions are in [ANALYSIS.md](ANALYSIS.md).
