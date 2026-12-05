# MAR compressor modernization — increment F.1: fixed lookahead DSP

Baseline acb57f0. Implement a bounded stereo circular programme delay with exact zero-delay passthrough. Capacity 7680 frames (20 ms at 384 kHz; 61,440 bytes of sample storage per compressor instance). Prepare-time duration converts to nearest sample at 8–384 kHz; invalid values rejected. The block core rejects negative delay and delays exceeding 20 ms at the actual sample rate. Reset clears active delay memory without altering latency. No allocation, locks, additional sample-loop transcendental functions or live read-head jumps in the delay.

CompressorBlockCore now accepts an optional final lookaheadSamples argument, default zero. It reads the key provider before delaying the programme, applies the existing detector envelope to the delayed programme, and mixes the delayed dry/wet signals in CompressorMixCore. History input represents the latency-aligned programme (rather than the advance key); detector telemetry still represents the actual key, and GR is the applied wet gain. Mono handling remains unchanged. latencySamples() is now an instance query; invalid preparation reports zero. At present CompressorModule still calls prepare with the default zero and reports zero latency; no selectable host Lookahead has been exposed yet.

## Local verification (actual GCC runs)

- CompressorLookaheadStandalone.cpp: 1,784,149 assertions passed in GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror; same under ASan/UBSan with leak detection and halt on UB. 36 combinations of sample rates and delays, exact sample delay and zero delay, randomized segmentation, invalid inputs, impulse alignment, reset and reprepare.
- CompressorLookaheadIntegrationStandalone.cpp: 12,584,968 assertions passed in GCC Release, and again under ASan/UBSan. 216 configurations (6 sample rates, mono/stereo, Peak/RMS, 0/50/100% mix, 0/5/20 ms); 3,456,000 processed frames in the randomized comparison, plus reset and transient checks. Reference explicitly indexes the delayed programme and uses the existing CompressorMixCore with the undelayed key. Exact audio, wet-GR extrema, dry identity and history bin alignment checked; zero-delay matches that reference exactly. Invalid lengths checked. This is a timing/composition regression, not an independent reference for the compressor envelope.
- Sustained 0.5 amplitude step at 48 kHz, -24 dB threshold, 4:1, hard knee, 5 ms attack, 100 ms manual release: first programme sample 0.496783 at zero delay versus 0.1305 with 480-sample (10 ms) lookahead. This illustrates advance detection, not a guarantee of peak limiting or subjective quality.
- All seven reconstructed baseline headers checked against remote Git blob hashes before editing. Exact tested production blobs: CompressorLookahead.h 658ffe0980466205ae28f68ce7066abef8ec9ab3, CompressorBlockCore.h 3586ab776c9d54a13c4bbebe50be699fb7eac1c9. Exact tested reference blobs: 49c674656064f184278e64cc9868063546eb879a and dd5b969d82dc41b4c83aba2f6df49eed447ac221. The counts are mostly per-frame assertions, not separate test cases. Native JUCE build and whole-chain allocation/CPU benchmark not run.

Reproduce from repository root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/CompressorLookaheadStandalone.cpp -o /tmp/lookahead
/tmp/lookahead
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off -I. tools/reference/CompressorLookaheadIntegrationStandalone.cpp -o /tmp/lookahead-integration
/tmp/lookahead-integration
```

## F.2 host integration gate

ProcessingModule contract requires getLatencySamples() remain constant between prepare calls. ModuleChain sums latency, prepares each slot's aligned dry path and global dry path, and advances SidechainContext's preceding latency after each slot. Use a prepare-time nonautomatable latency-affecting Lookahead control, 0–20 ms default 0; show requested vs applied/pending status and do not silently jump audio timing during playback. A later constant-reserve mode could support live automation but is outside this increment. Report prepared block latency to chain, leave own key read at preceding latency (do not add compressor's own lookahead to PRE/external key), and let following modules include it. Verify actual local/global bypass, host PDC, reorder/hold, downstream PRE/external alignment, old project defaults, prepare/resets, parameter order/version hints and GUI. Changing a host parameter while prepared is a request until reprepare; do not imply stop/start alone is sufficient. Native host integration is not yet implemented.

No Actions, main merge, new release, or standalone FineQ pin change.
