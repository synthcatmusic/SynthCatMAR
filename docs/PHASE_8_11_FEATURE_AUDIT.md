# FineQ — 8.11 combined headless audit (Band Solo, Spectrum Grab, EQ Sketch)

Baseline: cb46094; corrective commit 47c4a47. Source reconstruction from the owner-provided ZIP (archive commit 092cedd) plus current headless additions. Compared the changed paths with GitHub and verified the Git blob hashes of the modified headless model, new headers/tests, and exact CMake test registry. No claim that the complete JUCE source tree was reconstructed.

## Executed locally, Linux x86-64, GCC 14.2.0, C++17 Release
- Fresh Ninja build of the headless executables; CTest serial: 51/51 passed, 0 failures, 21.72 s.
- Band Solo: 2,313,030 checks (base), 3,238,249 (regional).
- Spectrum Grab: 175 peak detector checks, 574 direct drag checks.
- EQ Sketch: 556 numerical fitting checks, 213 stroke/worker/proposal checks.
- Global timeline: 221 checks; initial graph history: 31.
- Mixed 24-band test: 473,977 checks, fixed latency 12000 samples, FFT 2048/8192. Audio mean 0.286761 / 0.305696 ms per 257-sample block at 48 kHz; no guarantee of presented frame cadence or host real-time performance.
- After 47c4a47: added the prepared geometry test (58 checks strict GCC -O2 -Wall -Wextra -Wpedantic -Werror and ASan/UBSan, both pass). Exact header f35e9a3c3a8839e5637da0ce33b46cc9e7d47efb, test fd345824889da5655edb5094ce2844fa0c5cfb08, test registry 126a352efeed21134884192a974b12adf44eab1e. Rebuilt and ran CTest -j 2: 52/52, zero failures, 13.79 s.

## Audit finding and correction
Previously EQPanel selected a hard-coded 48 kHz stereo preview before the first live display frame, but Sketch requires the actual prepared host geometry. At other sample rates (or mono), the mismatch could reject a stroke in a paused project. Now the prepared host rate/layout drive the graph; mismatched telemetry is discarded and the default preview is used only when there is no valid prepared geometry. Sketch refreshes geometry before arming and checks panel visibility before application. Native regression for prepared 44.1/96 kHz hosts without audio telemetry added, not executed.

## Outstanding native/host validation
The full current JUCE source tree was not reconstructed or compiled in this audit. The local archive predates the new editor integration, and direct GitHub archive download was unavailable (DNS failure in container; archive inaccessible through web/download). New native Band Solo bypass/restore, Spectrum Grab and Sketch tests remain unexecuted in this audit. No Windows VST3 or REAPER validation of current head. Headless results do not prove UI interaction, host automation, safe realtime export or sustained displayed 60 FPS. Do not mark 8.11 fully validated until the outstanding native tests and host checks complete. No Actions requested, no merge to main.
