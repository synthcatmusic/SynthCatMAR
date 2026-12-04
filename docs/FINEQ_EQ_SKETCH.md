# FineQ — EQ Sketch numerical core

First increment: bounded greedy fit of an additive target response with up to eight minimum-phase Bell filters. Use 161 logarithmically spaced points on the existing full EQ frequency axis and actual StaticBiquad design/response. Add a candidate near the largest residual, compare frequency offsets, Q and gain, and refine coordinates monotonically in squared error. Default early-stop targets: 0.35 dB RMS and 1 dB maximum sampled error. These are goals, not guaranteed tolerances; the budget or lack of improvement can stop the fit first. No claim of global optimality. No APVTS writes, audio-thread calls or JUCE dependencies. Existing EQ state is not yet incorporated; the target is an additive correction, not an absolute master curve. Shelves, cuts, analog and linear modes not supported in this initial fit.

Linux GCC 14.2.0 C++17 -O2 -Wall -Wextra -Wpedantic -Werror -ffp-contract=off: 556 checks passed. ASan/UBSan -O1 with leak detection/halt-on-error: same 556 passed. Tested source blob ac6694aa419ae2001b042c0f2f07f675834d9ed5; test blob 1cd188f400ac76034364b744f9a0ea4ac7744618. Actual isolated results at 44.1/48/96 kHz:
- Single Bell -6 dB at 1 kHz Q=2: 1 band each; RMS 0.017735/0.009173/0.005684 dB; max 0.072026/0.037459/0.023444.
- Plus +4 dB at 3.5 kHz Q=.8: 2 bands each at default tolerances; RMS 0.063218/0.083840/0.104885; max 0.260932/0.391251/0.507754.
- Synthetic piecewise-linear triangular sketch: 2 bands each; RMS 0.218387/0.217846/0.217241; max 0.717878/0.703487/0.679100.
Tests also check reconstruction, repeatability, budget, invalid values and narrow errors. Errors measured on the fitting grid, not a dense independent grid.

Registered as headless suite 50. Full regression not rerun. Next: stroke sampling, worker scheduling, validated free-slot proposal and atomic application, UI preview and native/host tests. No Actions requested, no merge.
