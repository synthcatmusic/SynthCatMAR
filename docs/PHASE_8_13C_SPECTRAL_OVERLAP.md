# Phase 8.13c — spectral overlap diagnostic

Add independent C++17 InstanceSpectralOverlap for message-thread consumption of two registry entries. No audio, parameter or registry writes; no additional FFT, no production wiring yet. This is a symmetric, per-point common activity heuristic on the existing 128-point logarithmic peak-amplitude spectra, not integrated band energy, auditory masking, phase cancellation, correlation or a prescription to cut frequencies. Shared source remains POST of the complete MAR chain, not isolated FineQ. Do not mix it with differently calibrated local display values.

Reject same/unknown IDs, invalid epoch/sequence, stale (>500 ms) or future publication timestamps, >150 ms publication timestamp skew, invalid sample rate, unsupported/unknown FFT length or nonfinite/out-of-range spectral values. Publication timestamps are not source audio time: the skew gate limits publication age mismatch but does not establish synchronized audio. For each physical frequency require f >= 4 * max(fsA/NA, fsB/NB) and f <= min(fsA,fsB)/2. The lower bound is an original conservative resolution heuristic, not a guarantee of separable adjacent tones. Unavailable points are distinguished from valid points with zero score.

Let ramp(x,l,h)=clamp((x-l)/(h-l),0,1). Find each source's maximum dB value over the common comparable grid. For source X at a comparable point, activity X=min(ramp(dX,-80,-55),ramp(dX-peakX,-36,-12)). Balance=1-ramp(abs(dA-dB),6,24). Score=min(activityA,activityB)*balance. Return the per-point score, validity, count of comparable points and maximum score, not a global percentage of masking. Suggested display threshold 0.5. All thresholds are engineering choices, not psychoacoustic evidence; source gains, FFT windows, noise, smoothing, duration and resolution affect outcomes. No A-weighting or claimed perceptual weighting. Preserve valid zero scores for silence, disjoint components, or large level imbalance. No audio changes, no automatic EQ. UI should label overlap as potential spectral overlap and indicate unavailable points.

## Actual verification

GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread: 182,821 checks passed. Same 182,821 under ASan/UBSan with leak detection and halt on UB. Tests cover exact threshold cases, silence, disjoint components, relative level floor, level imbalance, stale/future/skew/invalid metadata, 324 combinations of source rates and FFT lengths (6x6x3x3), randomized symmetric bounded scores and grid validity, nine synthetic narrowband FFT-bin pairs projected with the production projector at 44.1/48/96 kHz and 4096/8192/32768: coincident 1 kHz peaks highlight only the expected neighborhood, separate 1 and 4 kHz peaks do not. These are synthetic spectral arrays, not listening tests or time-domain FFT accuracy tests. Verified local baseline registry and publisher hashes 975da8058dec263e7f73d70eb80cee0bb39dffd7 and 29ee5de2ef982e11a2318d209aab3c8c971e5e03. Exact tested new blobs: header adff32d6de60845a3f24e582605308dbdc1d69dc; test 3ac9af2573018445a0c99b93c206e593151fb409.

Reproduce from root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -pthread -I. tools/reference/eq/instance_overlap_test.cpp -o instance-overlap-test
./instance-overlap-test
```
Native JUCE integration and DAW tests still pending, including prior 8.13b worker tests. Next 8.13d: opt-in manager, explicit group/scope, local and selected remote snapshots with same projection, overlays/overlap, stale and resolution feedback. No changes to main, Actions, FineQ standalone pin, DSP or APVTS.
