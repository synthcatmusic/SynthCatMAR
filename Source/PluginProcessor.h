#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "DSP/Chain/ModuleChain.h"
#include "DSP/LockFree.h"
#include "Parameters.h"

class SynthCatProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int kMaxChannels = synthcat::dsp::ModuleChain::kMaxChannels;

    SynthCatProcessor();
    ~SynthCatProcessor() override = default;

    // AudioProcessor ------------------------------------------------------------
    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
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

private:
    static BusesProperties makeBuses();

    juce::AudioParameterBool*  bypassParameter = nullptr;
    std::atomic<float>*        inputGainDb  = nullptr;
    std::atomic<float>*        outputGainDb = nullptr;

    synthcat::dsp::ModuleChain chain;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthCatProcessor)
};
