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
            {
                const float expected = block*257+i < 2376 ? 0.0f : 0.5f;
                unchanged = unchanged && buffer.getSample (0, i) == expected && buffer.getSample (1, i) == -expected;
            }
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
            // POST first frame includes the zero-filled latency startup. DC
            // amplitude follows the periodic Hann-weighted nonzero fraction.
            double totalWeight = 0, activeWeight = 0;
            for (int i = 0; i < 4096; ++i)
            {
                const double w = .5-.5*std::cos (2*synthcat::dsp::SpectrumAnalysis::pi*i/4096.);
                totalWeight += w;
                if (i >= 2376) activeWeight += w;
            }
            const double expectedPost = 20*std::log10 (.5*activeWeight/totalWeight);
            expect (std::abs (frame.spectrum[3][0]-expectedPost) < 0.001);
            expect (frame.postStereo.correlationValid && frame.postStereo.correlation < -0.999);
        }
        proc.releaseResources();
        proc.readAnalysisSnapshot (frame);
        expect (!frame.valid);

        begin ("Temporary audition, host-declared offline guard and state restore");
        proc.prepareToPlay (48000, 4096);
        juce::AudioBuffer<float> audition (2, 4096);
        auto render = [&]
        {
            for (int i = 0; i < audition.getNumSamples(); ++i)
            {
                audition.setSample (0, i, 0.75f);
                audition.setSample (1, i, -0.25f);
            }
            proc.processBlock (audition, midi);
        };
        using Mode = SynthCatProcessor::MonitorMode;
        proc.setNonRealtime (false);
        proc.setMonitorMode (Mode::Mid);
        render();
        expect (audition.getSample (0, 4095) == 0.25f && audition.getSample (1, 4095) == 0.25f);
        proc.setMonitorMode (Mode::Side);
        render();
        expect (audition.getSample (0, 4095) == 0.5f && audition.getSample (1, 4095) == 0.5f);
        expect (proc.monitorIsActive());
        proc.setNonRealtime (true);
        render();
        expect (audition.getSample (0, 0) == 0.75f && audition.getSample (1, 0) == -0.25f,
                "offline path must be stereo from the first sample");
        expect (proc.getMonitorMode() == Mode::Stereo && !proc.monitorIsActive());
        proc.setNonRealtime (false);
        proc.setMonitorMode (Mode::Mid);
        render();
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        proc.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        expect (proc.getMonitorMode() == Mode::Stereo, "audition must not survive state restore");
        render();
        expect (audition.getSample (0, 4095) == 0.75f && audition.getSample (1, 4095) == -0.25f);
        proc.setMonitorMode (Mode::Side);
        render();
        proc.apvts.getParameter (synthcat::params::id::globalBypass)->setValueNotifyingHost (1.0f);
        render();
        expect (proc.getMonitorMode() == Mode::Stereo && !proc.monitorIsActive());
        expect (audition.getSample (0, 4095) == 0.75f && audition.getSample (1, 4095) == -0.25f);
        proc.releaseResources();
    }
};
static AnalysisProcessorTests analysisProcessorTests;
