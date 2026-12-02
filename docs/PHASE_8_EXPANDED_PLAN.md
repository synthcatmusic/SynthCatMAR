# Phase 8 expanded scope — competitive EQ and shared sidechain

Approved direction: attempt a credible functional alternative to Pro-Q 4, using independent algorithms and original SMT UI. Supersedes the eight-band/no-external-sidechain scope of PHASE_8_PLAN.md; its general engineering and validation constraints remain applicable. Target 24 stable slots, ten shapes (Bell, Low Shelf, High Shelf, Low Cut, High Cut, Notch, Band Pass, Tilt Shelf, Flat Tilt, All Pass); proposed +/-30 dB static and dynamic gain, 10 Hz–30 kHz stored with sample-rate-dependent effective limit; finalize range and per-shape semantics through reference tests. No claim of FabFilter algorithm equivalence, feature parity, quality or release schedule. Advanced features may need later versions.

8.0 Shared sidechain: optional auxiliary VST3 input, per-consumer INTERNAL (local), PRE (main input before gain), EXTERNAL (auxiliary). Core, bus/chain integration, detector controls and DAW gates are separate increments. Compressor, multiband per band, dynamic EQ and spectral dynamics first; spectrum reference comparison later. Transient shaper and saturation experimental only. Limiter protection must always use main audio: no external detector substitution. External control must never mix into main output; monitor audition separate, explicit and off by default. Stereo mastering stays default; stem/bus/mixture applications optional.

8.1 Ten static filter kernels and independent numerical references.
8.2 Integer and fractional slopes up to 96 dB/oct where appropriate; brickwall separate research, not a causal zero-latency ideal.
8.3 24-slot engine and L/R/M/S, stable slot IDs independent of creation/deletion and order.
8.4 Dynamic gain, peak/RMS, attack/release, threshold, ratio, knee, caps and linked routing.
8.5 External detector integration and automatic dynamics; internal remains default, explicit behavior on unavailable auxiliary input.
8.6 Analog Phase research against analog reference magnitude/phase, own design.
8.7 Linear Phase, fixed latency per prepare, resolution and pre-ringing tests.
8.8 Spectral Dynamics, research STFT/WOLA perfect-reconstruction baseline, per-bin gains, bounded CPU.
8.9 Host integration / append-only APVTS / state migration / routing; staged registration where appropriate.
8.10 Original interactive graph and 24 editable nodes, EQ tab.
8.11 Spectrum Grab and EQ Sketch (peak extraction / constrained optimization).
8.12 EQ Match / measurable Auto Gain, coordinate Phase 9 reference system.
8.13 Instance Manager / collision visualization, explicit lifecycle and process-boundary limits, no perceptual certainty claims.
8.14 Audit and candidate version; choose release scope from evidence, not feature count. Surround/Atmos deferred. Existing UI theme and language plan retained.

Official functional references (not implementation sources): https://www.fabfilter.com/products/pro-q-4-equalizer-plug-in ; https://www.fabfilter.com/help/pro-q ; https://www.fabfilter.com/help/pro-c ; https://www.fabfilter.com/help/pro-mb . Use independent DSP references. No proprietary assets/code.

## 8.0a — shared sample history (implemented standalone)
One audio-thread-owned history, allocated at prepare, independent of JUCE. Capture PRE and external before in-place processing of each <=2048-sample chain segment. Ring capacity = maximum preceding latency + max segment. Readers choose sample offset and actual preceding module latency; no allocations/locks in capture/read/reset. Samples carry channel count: 0 unavailable (including startup before history), 1 mono duplicated to both lanes, 2 stereo. Silence on an enabled bus is valid silence, not proof of disconnection. Nonfinite detector samples sanitized to zero. Invalid capture clears history validity; reset constant time. No retained host pointers; no signal added to master. Max supported delay 1048576 samples; actual chain latency must determine allocation. This is not yet attached to ModuleChain or the VST3 bus.

Independent chronological-vector oracle: 5,789,484 exact sample comparisons per run, GCC C++17 -Wall -Wextra -Werror -O2 and ASan/UBSan -O1 -g, both PASS; six delay capacities, five chunk maxima, seeded variable partitions/channel availability, mutation of original buffers, wrap, reset, invalid arguments/nonfinite inputs. Hash-verified header blob 3ccf60cdc8678b6b77a13d5859a4f5fbbdbabda0; test blob c55e7ad006914e5f1e484296d2c406a2307eea82. Standalone test requires asserts enabled (no NDEBUG). No JUCE compile, no measured allocation/CPU audit, no native host test yet.

## 8.0b — bus and chain integration (next)
Add optional initially disabled stereo auxiliary input, main mono/stereo independent; consider mono aux supported explicitly. Audit getTotalNumInputChannels consumers, use getMainBusNumInputChannels or bus-specific views for prepare, processing, meters and editor. Read/copy aux before modifying main; do not clear auxiliary-only channels; never process aux as main. Separate enabled bus from actual connection detection (host may deliver silence, do not infer disconnect from signal level). Ensure existing callers and layout fixtures use explicit disabled aux, preserve old main-only behavior, plugin identity, parameter IDs, state. Host/bridge may need PDC tests for aux routing; internal alignment only compensates preceding reported latency, not frequency-dependent phase shift or unreported host offset.

Capture per chain segment, expose read-only context only to opted-in modules, compute cumulative delay from active order, not requested order. Maintain history continuously across reorder or explicitly define reset/hold; route transition must stay on aligned dry while modules settle. Keep limiter main-only. No detector selection UI or APVTS until validated. Test channel layouts, 0/1/2 aux, main silence with loud aux, aux immutability, oversized blocks, active order changes, differing module latencies, global/local bypass, legacy recall, allocation and PDC. Then 8.0c detector integration Compressor and Multiband; EQ consumes same contract when ready. Host FL Studio and REAPER mapping tests required. Current code, main version and output unchanged in 8.0a.
