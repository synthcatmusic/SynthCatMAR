# Allocation tracking (real-time safety tests)

Goal: prove that `processBlock` / `ModuleChain::process` perform **zero heap allocations**, including while
bypass and routing transitions are running. The test counts allocations made by the calling thread between
`beginTracking()` and `endTracking()` (`Source/Tests/AllocationTracker.*`). The runner prints the coverage level
of the current build on its first line, and the tests log it again.

## Strategy per platform

| Platform / config | Mechanism | Coverage | Status |
|---|---|---|---|
| Linux, glibc (GNU ld) | `-Wl,--wrap=malloc,calloc,realloc,free` plus replaced global `operator new` | **Full** | Verified (tracker self-check proves both `new` and `malloc` are counted) |
| Windows, MSVC **Debug** CRT | `_CrtSetAllocHook` (sees every CRT allocation, `malloc` and `new` alike) | **Full** | **Verified on Windows** (reported by the project owner, commit fa29140): `Allocation tracking: FULL (MSVC Debug CRT allocation hook)`, tracker self-check and real-time allocation tests pass. Runs in the CI job `windows-tests-debug-crt` |
| Windows, MSVC **Release** | Replaced global `operator new/new[]` (incl. aligned variants) | **Partial** | Compiles and the `windows-vst3` job passes on Windows; logic verified on Linux by forcing this mode with GCC. The coverage line printed by the Release run was not reported to me |
| anything else (macOS) | same as MSVC Release | Partial | not built |

"Partial" means `new`, `std::vector`, `std::string`, `std::make_unique` are caught, but direct `malloc`/`calloc`/`realloc`
calls are **not**, and `juce::HeapBlock` / `juce::AudioBuffer` allocate through `malloc`. A passing result at Partial
coverage is therefore weaker evidence than at Full coverage. The test never pretends otherwise: it logs the
coverage level and, in the tracker self-check, only requires `malloc` detection when coverage is Full.

## Why not full coverage on MSVC Release?
- The linker `--wrap` trick is GNU ld specific; MSVC's linker has no equivalent.
- The Release UCRT does not expose `_CrtSetAllocHook` (it exists only in the Debug CRT).
- Macro-redefining `malloc` would only affect translation units compiled with the macro, not the plugin code
  linked from the static library, and is fragile with the standard headers.

## Options considered
- **Debug-CRT run (chosen, experimental):** full coverage of the same tests, at the cost of a second test build.
- **API-hooking libraries (Detours, MinHook):** full coverage in Release but adds a third-party dependency and
  patches process memory; rejected for a project that must not depend on proprietary SDKs.
- **Clang RealtimeSanitizer (`-fsanitize=realtime`, `[[clang::nonblocking]]`):** the best long-term answer
  (also detects locks and I/O, not just allocation), but needs Clang 20+; worth revisiting with clang-cl or a Linux CI job.
- **Windows Application Verifier / ETW heap tracing:** works out of process, not suitable as an automated unit test.

## What is still protected without tracking
The real-time code uses only memory allocated in `prepare()`: `std::array` scratch, `juce::AudioBuffer`
and `std::vector` buffers that are sized once. Reviewers should keep it that way; the Linux job guards it.


## Correction history
`return TRUE;` in the Debug-CRT allocation hook did not compile with MSVC (`TRUE` is defined in `<windows.h>`, which is not included).
The project owner changed it to `return 1;` (commit fa29140); the fix is part of the sources since 0.3.0.
