# Phase 7 — v0.7.0-RC1 gate

Candidate branch only: `feature/phase-7`, base `f9d94470ef1054eaa691859b58d8b327da8c0dd0`. Main remains `9f70e1a90767a1304be8b1099a30b2809b8f18e8`. Numeric plugin metadata 0.7.0 (JUCE/CMake); editor adds `-RC1`. No change to plugin or manufacturer codes or state format. No tag or GitHub Release.

Default CMake factory SELECTABLE (74 parameters), multiband bypassed by default, Minimum Phase and Minimum Latency. Explicit OFF/IIR/FIR remain for comparison. The constructor default used by legacy tests remains disabled; the new factory regression checks the compiled distribution instead. New source is based on the 7.4.1 candidate. Earlier isolated research implementations are not part of the production signal path. FIR fixed cutoff 180/2500 Hz. Live Switch remains experimental: 5 ms crossfade may cause deep brief cancellation; extra fixed FIR latency; dual engine CPU concerns at 192 kHz/B64. IIR global raw bypass phase interference also remains. The unsupported multiband configuration is pass-through only; no full-plugin out-of-range support claim. History during a phase switch follows the requested engine, not the final crossfaded audio. Solo/Mute affect the export.

## Acceptance gate
- Linux candidate compile and strict suite with original EBU files. Prior 7.4.1 evidence: 165 subtests, 28,588 checks, 118 comparisons, no failures or skips; not a substitute for RC1 results.
- Windows x64 Release build, tests, VST3 artifact and screenshots; Debug CRT allocation suite. On phase-7 push, download official EBU files and re-use the Release executable for strict tests; external download failure is a failed validation, not a pass. No EBU fixtures are included in Git.
- Owner smoke in FL Studio and REAPER: scan/upgrade from v0.6.0, old project recall and unchanged output with bypass, each dynamics module active, parameter automation and state recall, IIR/FIR, latency policy and live phase switch, PDC against latency-aligned reference, offline export and listening. At 48 kHz expected 2376 / 3592 samples for IIR minimum latency / FIR or Live Switch.
- Real-time load and GUI responsiveness; no guarantee at small buffers or high rates. Full-plugin sanitization and broad state fuzzing not yet done.
- Record exact commit/run, artifacts and actual results before owner-approved merge. Keep main and visibility unchanged. Do not publish a release or tag automatically.

## Recorded validation — 2026-12-02
See [RC1 validation record](PHASE_7_RC1_VALIDATION.md) for Build #63, the owner-run Windows official EBU log provenance, and FL Studio visual smoke evidence. Windows Release and Debug CRT passed; remote EBU staging failed HTTP 403, and the same Release executable passed strict official-file tests locally with no omissions. This is technical evidence, not EBU certification. Prior local Linux RC1 evidence predates the final compiler-policy commit; repeat strict Linux integration regression on the final tree remains open. REAPER, measured host PDC, recall, export, listening and full-plugin sanitization remain open. Draft review only; the candidate suffix and explicit merge gate remain unchanged.

## Integration approval — 2026-12-02
Owner confirmed checks in order and explicitly approved merging PR #5. See the approval addendum in PHASE_7_RC1_VALIDATION.md. This supersedes the pending owner-approval status above, not the technical limitations or missing independent evidence. v0.7.0 editor suffix removal is metadata only.
