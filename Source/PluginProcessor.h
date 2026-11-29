#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>

#include "DSP/Analysis/AnalysisWorker.h"
#include "DSP/Chain/ModuleChain.h"
#include "DSP/LockFree.h"
#include "DSP/Metering/MeteringEngine.h"
#include "Parameters.h"

class SynthCatProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int kMaxChannels = synthcat::dsp::ModuleChain::kMaxChannels;

    SynthCatProcessor();
    ~SynthCatProcessor() override = default;

    // AudioProcessor ------------------------------------------------------------
    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParameter; }

    // Shared state --------------------------------------------------------------
    juce::AudioProcessorValueTreeState apvts;

    /** Sample-peak mailboxes read by the GUI (lock-free). */
    synthcat::dsp::AtomicPeak inputPeak, outputPeak;

    /** The module chain. Modules must be added before prepareToPlay(); the plugin registers its own
        in the constructor, tests may add probe modules. */
    synthcat::dsp::ModuleChain& getChain() noexcept { return chain; }

    /** Loudness / peak / clipping analysis of the OUTPUT signal (after the chain and the global bypass).
        Read-only: it can never modify the audio. */
    synthcat::dsp::MeteringEngine& getMetering() noexcept { return metering; }

    /** Latest analysis frame: single message-thread reader only. */
    bool readAnalysisSnapshot (synthcat::dsp::AnalysisFrame& frame) noexcept { return analysis->readSnapshot (frame); }
    bool requestAnalysisConfiguration (std::uint32_t size, bool smooth, synthcat::dsp::AnalysisWindow window = synthcat::dsp::AnalysisWindow::Hann) noexcept { return analysis->requestConfiguration (size, smooth, window); }
    std::uint32_t analysisConfiguration() const noexcept { return analysis->configuration(); }
    void resetAnalysisPeaks() noexcept { analysis->requestPeakReset(); }

private:
    static BusesProperties makeBuses();

    juce::AudioParameterBool*  bypassParameter = nullptr;
    std::atomic<float>*        inputGainDb  = nullptr;
    std::atomic<float>*        outputGainDb = nullptr;

    std::atomic<float>*        meterOverThreshold = nullptr;
    std::atomic<float>*        meterAutoReset     = nullptr;
    bool                       wasPlaying = false;

    synthcat::dsp::ModuleChain chain;
    synthcat::dsp::MeteringEngine metering;
    // Large FFT workspace and triple-buffer storage live on the heap, not the host/test stack.
    // Ownership is established once in construction and never changes during processing.
    std::unique_ptr<synthcat::dsp::AnalysisWorker> analysis = std::make_unique<synthcat::dsp::AnalysisWorker>();
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthCatProcessor)
};
