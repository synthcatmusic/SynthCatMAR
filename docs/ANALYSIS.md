# Spectrum, stereo and audition (Phase 4)

## Spectrum
Six FFT sizes: 1024, 2048, 4096, 8192, 16384, 32768. Periodic Hann (default), Hamming, four-term Blackman-Harris and rectangular; 50% overlap. Bin spacing = fs/N. One-sided amplitude magnitude is normalized by window coefficient sum, with factor two for bins other than DC/Nyquist. dBFS amplitude floor is -160 dBFS; visible graph has a more limited range. 20 Hz to min(20 kHz, Nyquist); the NO BIN area indicates unavailable positive bin centres, not absence of sound. No artificial extrapolation. Bin spacing is not effective resolving bandwidth. Coherent gain correction is not universal amplitude recovery: off-bin scalloping and near-edge conjugate overlap are inherent. See [audit](PHASE_4_AUDIT.md).

PRE and POST are before and after the modular chain, before audible monitor. Independent L/R; BOTH overlays four traces, stereo stats use POST. Temporal smoothing averages bin powers (150 ms exponential time constant); optional 1/12, 1/6, 1/3 octave smoothing is a centred mean of available positive bin powers for display only. Not PSD or integrated band power. Peak hold is raw, resettable; gaps/configuration changes reset the analysis history.

## Stereo
M=(L+R)/2, physical side S=(L-R)/2. Scope horizontal coordinate is -S (left leans left), vertical M. Correlation is sum(LR)/sqrt(sum(L²)sum(R²)), width is sqrt(side energy/(mid+side energy)), balance is 10 log10(right energy/left energy), capped at +/-120 dB for one inactive channel. Undefined readings are not zero; silence is invalid. Stats use full FFT window, scope uses latest 1024 consecutive samples. Autozoom x1–x16 or manual x1/x2/x4/x8/x16, optional up to eight fading snapshots, 100 ms decay and 350 ms lifetime for trails. No effect on audio or stats. MONO CHECK means negative correlation warrants listening; not a universal mono-compatibility verdict.

## Audition and state
Stereo passes master unchanged. Mid and Side solo each play their respective component in dual mono, not antiphase stereo. Live transitions 20 ms; host-declared offline mode resets immediately. Stereo restored on valid state load, editor destruction, preparation, release, mono or global bypass (live ramp where applicable). Real-time export may not be identified by the host; select Stereo before exporting. All meters show the master before audition. State v3 stores FFT, window, smoothing, source, octave, hold, zoom, trails, scope and active panel; not measurement history or audition. No new automation IDs.

## Runtime
Audio thread captures paired samples in a bounded SPSC buffer; FFT worker assembles contiguous frames and publishes active payloads via triple buffer. GUI-only octave processing and scope trails. Drops are reported via live counter, with discontinuity handling. Stale timeout max(500 ms, 100 ms + N/fs in ms). No latency added. Analysis worker runs independently of the visible panel. See audit for limitations and benchmark scope.
