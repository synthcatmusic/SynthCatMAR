# MAR compressor modernization — increment E: programme-dependent Auto Release

Baseline bd5fbe8. Introduce an original bounded programme-memory release controller in each of the existing six Peak/RMS independent/linked detector envelopes. It tracks requested gain reduction, normalized by 12 dB and clipped to 0..1, with 100 ms charge and 500 ms discharge time constants. Interpolate the release coefficient between fast (0.25 x the reference Release, minimum 1 ms) and slow (4 x, maximum 5000 ms) endpoints according to memory. This is coefficient interpolation, not time-constant interpolation or a fixed two-stage release. Short events recover faster than sustained heavy attenuation with otherwise equal starting reduction. Attack coefficient and static threshold/ratio/knee unchanged. Manual returns the exact original release coefficient, while memory remains warm. Auto selection and endpoints use existing 20 ms automation ramps; no new sample-loop transcendental functions or allocations, no added integer sample latency. Added computations per lane, including Manual, have not been benchmarked. Other users of the shared DSP retain default Manual mode.

Append automatable compressor_auto_release bool, version hint 15, default false. Existing IDs and indices unchanged. Old state canonicalises missing parameter to false. Add AUTO toggle next to Release; knob remains reference time. Factory response presets preserve Auto setting, which is not part of their seven-field matching signature. Conventional parameter count 41; automatic-EQ/selectable-multiband MAR preview 932 (930 automatable); updated assertions for all EQ variants and common suffix. State roundtrip, UI/host mapping, preset preservation, actual sustained recovery, dry path, PDC and allocation regressions added but not executed in JUCE.

## Local validation

- CompressorAdaptiveReleaseStandalone.cpp: GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror, 2,822,500 checks passed. Same count with ASan/UBSan -O1 -g -fno-omit-frame-pointer -no-pie. Six rates 8–384 kHz, five release times, analytical memory reference, coefficient limits, short/sustained recovery, reset, invalid target and randomized settings.
- CompressorAutoReleaseIntegrationStandalone.cpp: 1,540,106 checks passed with GCC Release and separately ASan/UBSan, using -ffp-contract=off and SYNTHCAT_LEGACY_COMPARE. Includes 384,000 randomized stereo frames with bit-exact equality of audio and wet gain versus baseline Manual mode, analytical manual envelope, identical initial attack, bounded gain, dry identity and stereo symmetry during Auto/Manual transitions and control automation. Normal standalone build without optional legacy comparison: 1,156,106 checks passed.
- Exact local Git hashes matched baseline CompressorCore 120d730c571d6fd7453cad8253661b989dbc9abf, StereoCompressorCore 6f1f8f6763a80c6846faf605f87b187658c7c887, CompressorMixCore b81bbee4449b07a6e80dc5934d698c2c415ae90f, CompressorDetectorTelemetry 54a371254d511ddf395b172e7f83b6b48fb736a0. New core 2731d09fe74b251c1d96f455641018cda5e2c80c, mix ee9923289548eade251c260eb61f9e632d4376bc, controller beb84cc51c0893062b4f1227cad9ec9d3ddf9f41 and tests e947744d0ed848819847c46b4591edaf79187150 / baea4f34eedfe4738ed640825b68481fcf2dba80. Most assertions are per-sample, not independent test cases. Native JUCE build and listening/CPU tests remain pending.

Reproduce standalone from repository root:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/CompressorAdaptiveReleaseStandalone.cpp -o /tmp/auto-release
/tmp/auto-release
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off -I. tools/reference/CompressorAutoReleaseIntegrationStandalone.cpp -o /tmp/auto-integrated
/tmp/auto-integrated
```
For differential comparison, create temporary baseline/ containing the four original headers via git show bd5fbe8adc7504e743cfb7bedd8b175f35f70545:Source/DSP/Dynamics/<header>, replace namespace synthcat::dynamics with namespace legacy::dynamics in the copies, and compile second test with -DSYNTHCAT_LEGACY_COMPARE and include path to the parent of baseline/. Do not modify production sources to run the comparison.

No new Actions requested. No main merge, release or standalone FineQ pin change. Pending combined native validation of B–E and previous FineQ test correction. Next: lookahead architecture and explicit latency policy.
