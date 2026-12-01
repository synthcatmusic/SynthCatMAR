# Phase 7.3i3 — Phase-aware switching (experimental, isolated)

Base: 7.3i2 UI Refinement; the routing and dual-phase headers in the local source tree were compared byte-for-byte against the archive overlay. No existing source, JUCE build, APVTS parameter, UI, host latency policy or GitHub ref was changed in this increment. The UI refinement is retained in the cumulative overlay. New WOLA header is not referenced by the plugin. This is a feasibility study, not a production-ready solution.

## Method

The existing dual engine aligns IIR/FIR output times but does not align their frequency-dependent phases. The probe exports the actual aligned outputs from two ThreeBandRoutingCore instances, fixed cuts 180/2500 Hz, neutral ratio 1 or ratio 4 with -24 dB threshold. Six sample rates, six input types (critical sine, correlated stereo noise, attack/decay signal, each neutral and compressed), two switch directions, three FFT sizes (256/512/1024), three mixing methods (sample-domain linear, WOLA complex linear, WOLA polar). 36 probe records, 72 direction cases, 648 metric rows (linear baseline duplicated per FFT size). Tone selected by independent SciPy Butterworth SOS allpass calculation per sample rate. The phase-aware approach interpolates magnitude linearly and phase via shortest angular arc in each bin/channel. DC and Nyquist stay real. Near-zero bins select the non-negligible endpoint phase. sqrt-Hann analysis/synthesis, hop N/8, constant overlap normalization. The streaming C++ version adds exactly N samples latency relative to the already aligned dual engine; no allocation or host calls during processing. No claim that arbitrary time-varying spectra reconstruct perfectly or preserve stereo phase.

## Results

GCC Debian 14.2.0-19, NumPy 2.3.5, SciPy 1.17.0. Strict C++17 build, no fast-math. 540003 checks, maximum identity reconstruction error 7.77156e-16; same tests under ASan/UBSan; allocation build 540007 checks including positive control and zero ordinary new/new[] during tracked processing. 108 forward replay cases (6 rates x 6 signals x 3 windows), 895656 sample values, maximum difference 4.4408920985e-16 against independent FFT implementation. 1728 Python assertions, endpoint max error 2.22e-16, identity max 3.33e-16, mono max 0. No TSan necessary for this single-owner prototype; no concurrent integration tested.

Initial replay failed (0.00547643942058474 at 44100/neutral tone/N256) because the local Python crop was not aligned to the global hop grid; also Python round uses ties-to-even vs C++ llround. Corrected both reference scripts, no relaxation of tolerance or change to C++ core. Initial acoustic summary retained, corrected CSV is authoritative.

Critical neutral-tone minimum envelope over the nominal 5 ms ramp: worst linear -86.4074 dB, polar N256 -1.9215 dB, N512 -5.9800 dB, N1024 -11.6424 dB. Envelope measured via analytic Hilbert transform of full simulated record; not a perceptual result, not a general bound. N256 active-compression critical tone worst -9.4843 dB; max peak ratio +0.5993 dB relative to maximum of the two engine outputs within the expanded analysis interval. Independent channel phase interpolation may change stereo image; only identical-channel equality proven. Frequency rotation can introduce modulation; the maximum observed instantaneous-frequency deviation for neutral tone N256 is 164.38 Hz (Hilbert estimate). Windowing spreads the change beyond the nominal 5 ms ramp. No listening validation.

Isolated benchmark includes signal-generation overhead, 500 measured callbacks per case (one run, 50 warmup), 36 cases. Fixed intermediate weight 0.5 exercises continuous FFT load (not representative of normal sporadic switching); endpoints use cheap WOLA bypass. N256, stereo, B256: active mean 4.392%, 8.408%, 17.108% of callback budget at 48/96/192 kHz; endpoint 0.108%, 0.228%, 0.462%. B32 at 192 kHz active 19.661% mean, 74.092% p99, 4/500 over budget. All these are WOLA mixer-only, not dual-engine or full plugin cost. No hard realtime guarantee. Added N256 latency = 5.333 ms at 48 kHz; hypothetical total 3848 samples (80.1667 ms) in Live Switch at 48 kHz, not reported by current plugin. Larger FFT windows add more. Adding delay would require new host/PDC contract. Do not silently switch to this mode.

## Reproduction

Apply previous cumulative patch sequence (7.3i1-cumulative, 7.3i2-incremental, 7.3i2-ui-refinement) to f9d9447 as described in previous docs. Apply phase-7.3i3-experimental.patch from this archive (five new files only); alternatively copy new overlay paths. From full source root:

```
g++ -std=c++17 -O3 -Wall -Wextra -Werror -I. tools/reference/ThreeBandPhaseSwitchProbe.cpp -o /tmp/sc-probe
g++ -std=c++17 -O3 -Wall -Wextra -Werror -I. tools/reference/ThreeBandPhaseAwareWolaStandalone.cpp -o /tmp/sc-wola
/tmp/sc-wola
python tools/reference/three_band_phase_aware_study.py /tmp/sc-probe /tmp/sc-phase.csv
python tools/reference/three_band_phase_aware_replay.py /tmp/sc-probe /tmp/sc-wola
/tmp/sc-wola --bench
```
Repeat C++ test with -DSYNTHCAT_TRACK_NEW or -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer. Original UI package regression results are historical; no new full plugin/EBU/Windows build was performed in 7.3i3. Keep 7.3i2 live switch experimental and unchanged. Next: explore a no-extra-latency switching strategy (e.g. bounded signal-aware transition timing, with timeout and explicit tradeoffs), stereo-coherent rotation and listening tests before deciding to integrate WOLA; then proceed to final audit. No Actions used.
