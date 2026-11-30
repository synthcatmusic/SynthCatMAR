# Phase 6.5c consolidated local DSP audit — 2026-11-30

Audited source commit `318b21036b61235ec9c8f9398b6e7215ffe26f02`. This is a partial local audit, NOT a compiled/validated JUCE/VST3 or release. The private repository files used by the local C++ harness were transcribed from the exact connector responses into a temporary work directory and verified against Git blob hashes. GCC Debian 14.2.0-19, Linux x86-64, virtualized AMD EPYC 9V74, five visible CPUs. No Actions run launched: the monthly allowance is near exhaustion, no direct billing access; last notice 90% on 29 Nov. Main remains unchanged.

## Exact source and test provenance

| Source | Git blob |
|---|---|
| LookaheadGainScheduler.h | 35363f878c3bab9d8546537f3f565e62546ba618 |
| VariableLookaheadScheduler.h | bb4f768408a1bfc3a40916136606bc9adc14f19f |
| LimiterHistory.h | dfcb087c411cbf73cb4bccfe546cbc878c95fc6a |
| LimiterGainEnvelope.h | 7923646a3f15d21da35f1375f08c5a7430a6c752 |
| LimiterPeakDetector.h | 18dc570b948767bb53261c31d495a29202d473ab |
| LimiterEngine.h | 8bb2e716b8bfe581a334ea54149c7f97273d069f |
| GuardedLimiterEngine.h | 42ffa800503d2c77d70a4acce52e20da96e95c7e |
| StreamingOutputPeakGuard.h | d06925cdd2302eb110139ebbca2e111c47f0aee6 |
| LookaheadGainStandalone.cpp | c284246d201dd3455c7ed05432eee3f4c408c448 |
| LimiterHistoryStandalone.cpp | 843136bdf587b381c62d50d89bf74abed2e2c672 |
| LimiterGainEnvelopeStandalone.cpp | 25dd3f05b7d9a505025b9541ee18ac4382942e3e |

## Executed tests

| Suite | O3 checks | ASan/UBSan checks | Failures |
|---|---:|---:|---:|
| Lookahead fixed/variable | 471655 | 471655 | 0 |
| History | 5260514 | 10785745 | 0 |
| Envelope fixed/dynamic | 1463706 | 1463706 | 0 |
| New simultaneous-control audit | 3148512 | 3148512 | 0 |

Additional history ThreadSanitizer: 850485 checks, 0 failures, exit 0, no TSan diagnostics. Concurrent counts vary with scheduling. No proof of race-freedom outside exercised history code. All optimized builds used -std=c++17 -O3 -Wall -Wextra -Wpedantic -Werror; thread test uses -pthread. ASan/UBSan flags: -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie. TSan: -O1 -g -pthread -fsanitize=thread -fno-omit-frame-pointer -fno-pie -no-pie.

New Source/Tests/CombinedLimiterAuditStandalone.cpp reproduces the local audit (only include path relocated). Six rates, mono/stereo, three synthetic stimuli, 8193 frames each = 36 configurations / 294948 frames. Abrupt varying ceiling, 0/20/5.3 ms lookahead, release/link retargets, continuous trim modulation simultaneously. Independently generated normalized Kaiser coefficients using std::cyl_bessel_i and explicit causal convolution (no engine kernels/history reused), all 8x phases, 528-sample zero flush. Compared reconstruction peaks and aligned gain/ceiling telemetry. Optimized and sanitizer numerical results identical: max actual grid/target 0.999990011534902 (excess -8.67591387931351e-05 dB relative to internal margin-adjusted target); max direct-vs-detector error 4.44089209850063e-16; max audio vs aligned gain product error 2.36668067643553e-08; no violations or nonfinite output, minimum mean channel energy 1.34481102703678e-05. Not a continuous ideal reconstruction guarantee. This exercise is not a listening test, arbitrary-signal proof, or JUCE smoothing/automation test.

## Observational performance

Source/Tests/LimiterBankBenchmarkStandalone.cpp reproduces local benchmark. 6 rates x 2 channel counts x 3 callback sizes (64/256/1024) x fixed/variable = 72 cases, guard B256, 8192 warm + 8192 timed samples, one sequential pass with fixed 5ms then variable 5ms; not randomized or statistically paired. Callback wall time / block duration, not OS CPU load.

| Hz | fixed stereo 256 mean % | variable stereo 256 mean % |
|---:|---:|---:|
|44100|7.87562|8.87974|
|48000|8.67075|12.3069|
|88200|16.3115|19.1675|
|96000|17.4671|19.7011|
|176400|31.7694|38.4775|
|192000|35.6942|41.1219|

Fixed 36 cases: maximum case mean 36.1692%, max observed block 101.496%, 1 over-budget block. Variable 36: maximum mean 41.1219%, max block 91.889%, 0 over-budget blocks in this run. Max paired sequential mean ratio 1.47126888845. Scheduling noise (notably 48 kHz) and isolated DSP scope prevent hard real-time claims or claims of performance superiority. sizeof bank 1180000 bytes per channel, engine 700480 bytes excluding banks: stereo engine+bank storage 3060480 bytes (~2.92 MiB), excluding module/history, heap bookkeeping, analysis, host and other modules.

## Remaining gate

Core tested subsets pass. No DSP changes made in this audit. Newly added test is wired to the manual Linux workflow; existing regression suites preserved. No full checkout/compile of JUCE, APVTS, chain, dry trim, processor, editor, VST3, allocation instrumentation, all older offline references or Windows Debug CRT performed in this local audit. Host integration, peak/phase behaviour during local/global bypass, measured PDC, state restoration, actual CPU and listening, official EBU files, broader near-Nyquist continuous reconstruction remain pending. The 20 ms bank adds CPU/memory and conservative ceiling-window attenuation; assess after actual DAW validation. Full manual Linux audit and Windows host audit required before claiming Phase 6.5c validated, no merge/version bump. Do not equate history sample peaks with true peak. No new Actions minutes requested.

## Follow-up local guarded-engine regression (2026-11-30)

Executed the existing `Source/Tests/GuardedLimiterEngineStandalone.cpp` (blob 6e28639edd22e754c5ca2e412fe8703f74ebb340) and offline reference `Source/DSP/Limiter/OutputPeakGuardResearch.h` (blob bafea5122f8a89b4ebcaf2321924757f5dc8c902) against the same DSP blobs listed above. All dependency and test Git hashes verified in the local filesystem. GCC 14.2.0, C++17. Optimized flags -O3 -Wall -Wextra -Wpedantic -Werror; sanitizer flags -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie. Both executions completed with 3,257,168 checks, zero failures, identical reported metrics: max_gain_error=2.2204460492503131e-16, max_audio_error=0, max_FIR_excess_relative_target_db=-8.6621252084998718e-05, object_bytes=700480. Includes fixed-path offline reference comparison, trim modulation, dynamic ceiling at six rates and three modes, variable lookahead offline reference, invalid prepare, reset and nonfinite inputs. Zero audio error refers specifically to the fixed comparison metric; dynamic tests use their existing tolerances. No changed tolerances or DSP source.

Full JUCE compile was investigated but unavailable in this container: JUCE checkout/headers absent, pkg-config cannot locate ALSA, FreeType and Xext development packages, and git ls-remote of the public JUCE 8.0.8 tag failed with DNS resolution error. Do not treat standalone evidence as JUCE integration or Windows validation. No Actions dispatch made. Run manual True Peak detector audit first, then Limiter host adapter audit on feature/phase-6 after confirming the December allowance; require green logs on the same candidate SHA before starting 6.6. Full Debug CRT/host PDC/listening/release validation remain pending.
