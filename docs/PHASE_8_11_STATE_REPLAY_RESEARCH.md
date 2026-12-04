# FineQ — IIR state reconstruction research (history replay)

Baseline 63b7e3f. This is a standalone diagnostic, not a production DSP change. Replaying a finite history of the actual per-slot input into a freshly prepared target biquad reproduces its state exactly if the entire relevant input history is present and both filters started at zero. In a cascade the historical slot input is not generally the main programme; simultaneous upstream edits also change the counterfactual input. Do not copy raw DF-II-T state between different coefficients and assume equivalence. No production history storage, mailbox, state transfer, pre-roll or PDC change.

Actual local GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off and ASan/UBSan -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie (leak detection / halt-on-error): 21,572,730 checks passed in each. Exact baseline StaticBiquad.h blob 122031bc10d5fe2eba613d491151f5f90a5a1b45; test blob 42ad87e491e57b621e115d0d6c8113944cc3a4a2. Local source from earlier owner archive with exact kernel hash verified. Ring ordering/wrap, reset, invalid sample sanitisation, exact finite complete-history oracle, 216 mono section scenarios at 48 kHz: 3 shapes, 4 frequencies (10/100/1000/10000 Hz), 3 Q values (.707/10/30), gain +/-12 dB, 3 signals (tone, mixed deterministic noise/tone, tone followed by silence). Shelves use slope 1 and do not depend on Q. Reference starts at zero two seconds before probe, not infinite steady state. Peak absolute linear error during first 20 ms after initialisation, averaged or maximised across scenarios:

| Past replay | Mean peak | Worst peak | Difficult Bell subset mean peak | Difficult subset worst |
| --- | ---: | ---: | ---: | ---: |
| 0 ms | .0879094057 | .357816582 | .183664323 | .357816582 |
| 50 ms | .0186320783 | .290642954 | .136390214 | .290642954 |
| 250 ms | .00766408576 | .208316401 | .068790223 | .208316401 |
| 1000 ms | .0020273277 | .0813337108 | .0182459493 | .0813337108 |

One second improved 185 cases and worsened none versus cold start at 1e-12 tolerance. This is not a comparison with actual production crossfade audio or its 50 ms live warm-up; it measures raw target output error. A finite history cannot guarantee exact state for arbitrary IIR input. No universal error bound or perceptual claim.

Optimized local timing diagnostic, seven repetitions, 48 serial section replays from a shared history (not full concurrent cascade, not host callback). Median/max ms: 50 ms history 1.869853/3.685785, 250 ms 10.54167/15.345863, 1 s 41.709707/46.568127. Memory for distinct per-slot stereo double histories: 921600/4608000/18432000 bytes respectively, excluding metadata. A 257-sample block at 48 kHz is 5.354 ms. Synchronous replay for all bands is not acceptable as a general audio callback path. Timings are diagnostic on virtual host and are not guarantees.

Next research: bounded incremental replay or off-audio preparation from a coherent history snapshot, with explicit sample clocks, catch-up cost and stale request rejection; compare actual transition output against existing method, consider cascaded band input changes, allocate storage off audio owner, preserve deadline and old-bank fallback. Do not reduce non-neutral warm-up further based on this study alone. Registered as headless suite 66. Full regression, native and DAW validation pending. No Actions requested, no main merge.
