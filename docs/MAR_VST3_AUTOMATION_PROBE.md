# MAR — actual VST3 automation processing probe

Baseline abc6483 native Linux x86-64 VST3 from consolidation B, unchanged binary. Standalone SDK host loads component/controller, connects both, verifies unique exported IDs and 924/926 automation flags, activates audio buses (stereo main, auxiliary disabled), prepares 48 kHz float32 with 257-frame blocks, and submits single-point host inputParameterChanges queues to IAudioProcessor::process at offset zero. No direct APVTS access. 349 blocks per steady-state measurement, with short sleeps during settling to allow the EQ control worker to progress. A 1 kHz sine, amplitude .05, is used throughout. Checks finite matching stereo output, successful calls and unchanged reported latency on every block. Actual Clang 17 C++17 -O2 Linux SDK build and Xvfb execution passed: latency 14376 samples; input +6 dB measured +6; output -6 dB cumulative -2.73399e-07 dB; EQ bypass off plus enabled Bell and -6 dB gain measured -6; subsequent +6 dB measured +6. Probe blob 951a75e55c8c95e45a3efe9e042e1e697c3d435a. Tolerances .08 dB global, .12 dB EQ. No sample-accurate or real DAW recording claim; only tested these five parameter IDs, one rate/block size and sustained values. No full automation of all controls, preset recall, Windows or host deadline guarantees.

Reproduction:
```sh
clang++ -std=c++17 -O2 -I/path/to/JUCE/modules/juce_audio_processors/format_types/VST3_SDK tools/reference/MARVST3AutomationProbe.cpp -ldl -pthread -o mar-vst3-automation
xvfb-run -a ./mar-vst3-automation "/path/to/SynthCat Mastering Toolkit.vst3/Contents/x86_64-linux/SynthCat Mastering Toolkit.so"
```
No product DSP changes, no Actions requested, no main merge.
