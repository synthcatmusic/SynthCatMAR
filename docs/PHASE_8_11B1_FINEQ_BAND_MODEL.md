# Phase 8.11b1 — editor-only command foundation
Base eda0d37. Build #77 (108db31) passed 216 registered test groups / 463771 checks / zero failures / one expected missing EBU fixture. Owner reports preset-ready resolves the observed FL Studio preset rejection; this is partial host acceptance, not full PDC/recall validation.
 
Candidate adds a pure C++17 editor model, deterministic context/modifier resolver, stable slot allocation, frequency-ordered range selection and hit-test ties. Creation proposals use existing FixedHostControls and validation, never modify the source on failure, and reject stale snapshots. Preserve all independent spectral regions and engine settings. Only an exactly default base slot is considered free, unless reserved by the session; a disabled non-default slot remains occupied. A disabled exact-neutral slot cannot be distinguished from an unused slot after legacy recall: no new persistent identity is introduced in b1. Existing spectral controls remain independent; spectral creation intent is recognized but explicitly rejected until the per-band schema and DSP are validated. Contextual shape zones are an original provisional UX policy, not a claim of FabFilter equivalence.
 
Local standalone test against existing EQ headers: optimized GCC C++17 with strict warnings and ASan/UBSan, 2097 checks each passed; actual host and new JUCE native wrapper remain pending CI. Reproduce from repository root:
```
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -I. tools/reference/eq/fineq_band_model_test.cpp -o fineq_model_test
./fineq_model_test
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I. tools/reference/eq/fineq_band_model_test.cpp -o fineq_model_san
./fineq_model_san
```
 
No existing UI event hookup, APVTS writes, parameter IDs, state schema, preset recipes, DSP, latency or plugin version changes. Next b2: message-thread adapter and contextual creation, normalized APVTS validation and balanced gestures through existing transactional preset path; selection/drag/wheel integration follows. No main merge or release.
