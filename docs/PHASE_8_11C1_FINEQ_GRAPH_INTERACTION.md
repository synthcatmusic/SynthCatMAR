# Phase 8.11c1 — graph selection and wheel candidate
Base 220f93a. Adds Ctrl toggle / Shift frequency range selection, rectangle selection, visual group highlighting, and transactional wheel adjustments of Q (or half-step cut order), Ctrl gain, Alt dynamic range, Shift fine (except minimum cut-order increment). Mixed incompatible group edits reject atomically; hovering an unselected node targets only it. Existing plain node drag selects and moves one band; relative group dragging, axis locks, ruler zoom/pan, other node modifiers and linked gain/range are deferred. No new APVTS IDs, schema, DSP or latency changes. Existing preset load clears graph selection; inactive non-default nodes remain selectable. This is a staged UX policy, not full Pro-Q parity.

Local standalone GCC C++17 -O2 -Wall -Wextra -Wpedantic -Werror and ASan/UBSan: each 15912 checks PASS (all slot-pair selection/rectangle combinations, six rates, mono/stereo, group Q/cut order and rejection/preservation). Reproduce:
```
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/eq/fineq_graph_interaction_test.cpp -o fineq_graph_test
./fineq_graph_test
```
Native APVTS group-wheel tests authored in EQPanelRenderTests, not yet run. Actual mouse dispatch, HiDPI, full Windows regression and DAW acceptance pending. Do not merge main. Skip CI for this increment while prior Build #78 runs; combine validation of b2/c1 afterward.

## CI gate
Build #78 at 930631a passed Windows Release: 219 test groups, 465871 checks, zero failures, one expected missing official EBU fixture. Its new b1 groups passed 2100 checks. This is not a validation of b2 or c1. Request one combined focused Windows Release run for the current candidate; other jobs remain deferred by the existing FineQ preview workflow policy. No changes to tests or DSP in this validation-record commit.
