# RC1 CI investigation: Windows and compiler floating-point contraction

Build 59: both Windows test executables stopped before the multiband tests; the
large stack frame was reproduced with a 512 KiB Linux stack. The test fixtures
were moved to the heap in e7d5ba9. Build 60 passed the Release and Debug suites
with 166 tests and one explicitly allowed omission (external EBU files). The
Release VST3 was built and uploaded. The subsequent official EBU staging step
failed with HTTP 403; the measurements did not run on Windows. The official
archive's SHA-256 is unchanged. The new workflow separates this external gate
from the Windows build and reuses the Release test executable. The official
direct ZIP URL is attempted first; access denials remain failures. No corpus
files are redistributed.

Build 61 (diagnostics only): Ubuntu GCC 15.2.0 reproduced the bit-exact stereo
swap failure (one ULP, 8000 Hz, sample index 649) with default -O2. Disabling
floating-point contraction alone passed all 589854 checks; disabling inlining
also passed. Disabling vectorization, builtin pow, or the selected IPA passes
individually did not fix the baseline. This isolates contraction in optimized
code as the triggering configuration; it does not identify a particular
machine instruction or prove every architecture bit-identical.

The production CMake target and its consumers use -ffp-contract=off with
GNU/Clang, /fp:precise with MSVC. Explicit std::fma calls are unaffected. The
standalone compressor CI and Python reference probe use the same no-implicit-
contraction policy on GCC. No assertion or tolerance was modified. Numerical
and performance regression on newly built binaries remains a release gate.

A Phase 7 push marked [compressor-only] runs the normal compressor gate and EBU
preparer tests without Windows rebuilds. [diagnostics-only] runs the comparison
matrix instead of the normal gate. Both have a separate concurrency group;
ordinary pushes and PRs still run full CI. Neither focused run is a substitute
for full release validation.
