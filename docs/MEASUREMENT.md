# Loudness, peak and clipping measurement (v0.3.0)

Status: implemented and validated **on Linux** against synthetic signals regenerated from the EBU specifications and against an
independent reference implementation. **Not yet validated on Windows/MSVC, not run against the official EBU WAV files, and not
certified by any body.** Read "Limitations" before relying on a reading for a delivery specification.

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
* **Fixed memory, no allocation in the audio thread.** Gating blocks are stored in a histogram of 0.01 LU bins (-70 ... +40 LUFS), each bin keeping its block count and the *exact* sum of block energies. Only the position of a gate edge is quantised (to 0.01 LU), so a session may last any time without memory growth. Verified: 1 hour of audio, no drift.
* **Lock-free hand-over to the GUI.** Snapshots travel through a wait-free triple buffer; the history graph (10 min at 10 Hz) uses atomic floats.
* **Robustness.** NaN, infinity and absurd values are replaced by 0 before reaching the recursive filters; the meter recovers immediately.
* **K-weighting for any sample rate.** The analogue prototype that reproduces the BS.1770 coefficient table at 48 kHz (to 1e-12) is mapped to other rates by the bilinear transform. BS.1770 prints coefficients only for 48 kHz.
* **True peak.** Oversampling x4 below 96 kHz, x2 from 96 to 192 kHz, none from 192 kHz (there the true peak equals the sample peak). The interpolation filter is our own Kaiser-windowed sinc (49 / 65 taps per phase) with cut-off at the input Nyquist frequency; BS.1770 gives an example filter but does not mandate one. Phase 0 reproduces the input exactly, so true peak can never read below the sample peak. The estimate is delayed by 24 input samples (0.5 ms at 48 kHz).
* **CPU**: 0.4 - 1.1 % of one core for stereo at 44.1 - 192 kHz (measured, Linux, one run).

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
The LRA difference is the 0.01 LU bin width of the percentile search (bound 0.005 LU).

### Third-party cross-check: pyloudnorm
pyloudnorm reads **0.02 - 0.05 LU higher** than this meter (0.046 / 0.042 / 0.021 LU at 44.1 / 48 / 96 kHz). Reason, measured in `tools/reference/kweight_check.py`: its RLB high-pass is designed with a different gain normalisation and deviates by up to 0.04 dB from the BS.1770 coefficient table, which this meter reproduces exactly. It is therefore only used as a loose (0.06 LU) sanity check, not as a reference.

### Robustness / safety
Bit-identical results for block sizes 1 ... 10000; reset returns the meter to the state of a new one (bit-exact); NaN/Inf recovery; one hour of -23 dBFS tone stays at -23.0 LUFS with elapsed time 3600 s; the history ring wraps correctly after 11 minutes; zero heap allocations in `process()` (Linux: full coverage; see `ALLOCATION_TRACKING.md` for Windows); two-thread stress test of the lock-free snapshot (no torn or reordered values).
Mutation check: five deliberate faults (no absolute gate, wrong LRA percentile, wrong RLB frequency, -0.45 dB interpolator gain, doubled clip threshold) made 19 tests fail.

## Official EBU test files
The EBU loudness test set (v5.0, https://tech.ebu.ch/publications/ebu_loudness_test_set) is not redistributed here and was not reachable from the development environment.
`EbuOfficialFilesTests` evaluates cases 1-5, 9-23 and Tech 3342 1-4 from a folder given by the environment variable `SYNTHCAT_EBU_TEST_DIR`; without it the test is reported as **SKIPPED**, never as passed. The harness itself is verified on every run by writing regenerated signals as 24-bit WAVs with the official naming scheme and reading them back (58 files).
File names of the official set were written from memory of the published naming scheme; if a file is not matched it is listed as "not evaluated". The experimental CI job `windows-ebu-official-files` downloads the set (URL not verified) and runs the tests with it.

## Limitations (read before relying on a number)
1. Mono and stereo only. No 5.1 / 22.2 weighting, no LFE exclusion (BS.1770 Annex 1 multichannel layouts and Annexes 3-4 are not implemented). I could not verify in this session exactly what BS.1770-5 changed relative to BS.1770-4 for the mono/stereo algorithm; the implementation follows the method that EBU Tech 3341 / 3342 specify, which is what the validation above tests. This is **not** a certified BS.1770-5 implementation.
2. Windows/MSVC, FL Studio, REAPER, Ableton: not verified for 0.3.0.
3. Official EBU files and ITU-R BS.2217 compliance material: not run.
4. M and S are evaluated at 10 ms slice boundaries (the window end is quantised to 10 ms); gating blocks sit on a 100 ms grid starting at the reset. Results can differ from a meter with another block phase by the usual block-alignment effect (not more than what the EBU tolerances allow).
5. Integrated loudness and LRA use a 0.01 LU histogram: observed deviation < 1e-5 LU (integrated) and 1.5e-4 LU (LRA); worst-case bound 0.005 LU for LRA.
6. LRA needs 3 s to start and is flagged "settling" for the first 60 s (Tech 3341 sec. 2.4); on very short material it is not meaningful.
7. True peak uses our own filter: accurate to <= 0.03 dB on the tested signals up to 19.2 kHz (48 kHz), but content in the last ~10 % below Nyquist is under-estimated because the cut-off is at Nyquist. Not guaranteed for every signal; it is an estimate, as BS.1770 itself says. At >= 192 kHz it equals the sample peak.
8. The loudness readout includes everything the plugin outputs, including the 20 ms global-bypass crossfade and any routing transition.
9. Measurement runs whenever the host calls the plugin. Hosts that process while stopped feed silence (ignored by the gates); use `Auto-Reset On Play` or the RESET button to restart.
10. Sample rates other than 44.1 ... 192 kHz are untested (slices are rounded to whole samples).
