# Limiter response presets — Phase 6.6c candidate

| Preset | Ceiling dBTP | Lookahead ms | Release ms | Stereo Link % |
|---|---:|---:|---:|---:|
| Transparent | -1 | 5 | 150 | 100 |
| Punchy | -1 | 2 | 50 | 100 |
| Smooth | -1 | 10 | 300 | 100 |
| Aggressive | -0.3 | 3 | 40 | 100 |
| Streaming | -1 | 5 | 200 | 100 |
| Wide Stereo | -1 | 5 | 150 | 75 |
| Broadcast | -2 | 10 | 250 | 100 |
| Classical | -1 | 15 | 500 | 100 |

These are factory starting points, not content-adaptive algorithms or guaranteed perceptual effects. Wide Stereo is partial primary stereo linking, not widening; final guard common gain remains. Streaming and Broadcast do not set LUFS or guarantee platform, EBU R128 or codec compliance. Aggressive's higher ceiling has less headroom. Audition at safe monitor level; presets can change loudness even without changing drive.

Only the four response parameters are written, via per-parameter beginChangeGesture/setValueNotifyingHost/endChangeGesture on the message thread. Input Gain, legacy Pre-Limiter Gain, Drive, Output Trim, local/global bypass, saturation, analysis and history settings remain untouched. Host automation may override them, and four parameter notifications are sequential rather than atomic. Existing smoothing and fixed PDC apply; no DSP changes, no new APVTS parameter, no version or state format bump. Factory ID is derived by matching current plain parameter values within .001 units; Custom is a read-only indicator for unmatched values. Manual and host changes, and restored states, are reflected without writing any parameters. No new persisted preset ID. Custom user files and global presets remain Phase 11.

Local GCC 14.2 C++17 optimized and ASan/UBSan standalone model tests each passed 223 checks (range/step, unique tuples, finite inputs, matching tolerance and invalid IDs), 0 failures. Both verified source blobs. JUCE UI tests added for all factory values, unchanged gain/bypass, manual/host change and restored state matching; pending actual build. No CI dispatched. No main modifications.

Phase 6.7a: timer reflection no longer overwrites a ComboBox selection pending its asynchronous onChange; lastReflectedPreset tracks the last programmatically reflected ID, only explicit selection applies values. Added deterministic test of the interval before delivery. This is a static mitigation, pending JUCE execution.
