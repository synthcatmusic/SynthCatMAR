#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include <chrono>
#include <thread>

class AnalysisProcessorTests final : public synthcat::test::SynthCatTest
{
public:
    AnalysisProcessorTests() : SynthCatTest ("Phase 4: processor analysis integration") {}

    void runTest() override
    {
        begin ("Processor does not embed the large FFT workspace");
        expect (sizeof (SynthCatProcessor) < sizeof (synthcat::dsp::AnalysisWorker),
                "Keep FFT storage off the processor stack; check multi-instance Debug CRT regression");

        begin ("Read-only PRE/POST capture through processor and release");
        SynthCatProcessor proc;
        proc.setRateAndBufferSizeDetails (48000.0, 257);
        proc.prepareToPlay (48000.0, 257);
        juce::AudioBuffer<float> buffer (2, 257);
        juce::MidiBuffer midi;
        bool unchanged = true;
        for (int block = 0; block < 16; ++block)
        {
            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                buffer.setSample (0, i, 0.5f);
                buffer.setSample (1, i, -0.5f);
            }
            proc.processBlock (buffer, midi);
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                unchanged = unchanged && buffer.getSample (0, i) == 0.5f && buffer.getSample (1, i) == -0.5f;
        }
        expect (unchanged, "analysis must not modify unity-gain audio");
        auto storage = std::make_unique<synthcat::dsp::AnalysisFrame>();
        auto& frame = *storage;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (5);
        while (std::chrono::steady_clock::now() < deadline)
        {
            proc.readAnalysisSnapshot (frame);
            if (frame.valid) break;
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        expect (frame.valid && frame.endPosition == 4096 && frame.dropped == 0);
        if (frame.valid)
        {
            expect (std::abs (frame.spectrum[0][0]+6.0206f) < 0.001f);
            expect (std::abs (frame.spectrum[3][0]+6.0206f) < 0.001f);
            expect (frame.postStereo.correlationValid && frame.postStereo.correlation < -0.999);
        }
        proc.releaseResources();
        proc.readAnalysisSnapshot (frame);
        expect (!frame.valid);
    }
};
static AnalysisProcessorTests analysisProcessorTests;
