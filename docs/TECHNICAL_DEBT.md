# Known technical debt

- True peak may underestimate near Nyquist (Codex observed residual -1.385 dB in a synthetic sweep); 192 kHz and above use sample peak. Resolve or establish conservative bounds before Phase 6 makes ceiling guarantees.
- Exact integrated gating uses a finite 65536-entry reserve, approximately 4.2 MB per instance; approximation is flagged after exhaustion. Validate long sessions and memory scaling.
- EBU download returns HTTP 403 from hosted runners. Local original-corpus audit passed 118 comparisons on 64 WAVs for the corrected DSP; six files outside that audit scope. Full external Windows validation remains separate.
- Windows Release allocation tracking is partial; Debug CRT and Linux tracking have different coverage. Tests are evidence only for exercised scenarios.
- Preserve the Phase 2 documented reorder transition through dry audio and evaluate audibility/latency when real processors are introduced.
- Phase 4 core, paired capture and configurable FFT worker are connected to the processor and spectrum view (PRE/POST L/R and stereo readings, 500 ms stale timeout). Build #19 passed routine Windows CI; owner screenshots show spectrum and vectorscope. Build #20 passed routine Windows CI; scope autozoom shown in owner screenshot. Four alternative FFT windows implemented, pending CI. Audible monitoring, state persistence for analysis controls, profiling and full concurrency/host validation remain pending.
