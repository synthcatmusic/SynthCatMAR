#pragma once

#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "DSP/LockFree.h"
#include "Parameters.h"

class SynthCatProcessor final : public juce::AudioProcessor
{
public:
    /** Processing is done in fixed-size chunks so that no scratch memory ever depends on
        the host's block size. Hosts may legally send blocks larger than the size they
        announced in prepareToPlay(). */
    static constexpr int kMaxChunk    = 2048;
    static constexpr int kMaxChannels = 2;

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

private:
    static BusesProperties makeBuses();
    void processChunk (juce::AudioBuffer<float>& buffer, int startSample, int numSamples, int numChannels) noexcept;

    juce::AudioParameterBool*  bypassParameter = nullptr;
    std::atomic<float>*        inputGainDb  = nullptr;
    std::atomic<float>*        outputGainDb = nullptr;

    using GainSmoother = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>;
    using MixSmoother  = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;
    GainSmoother inputGain, outputGain;
    MixSmoother  bypassMix;                       // 0 = processed, 1 = bypassed (dry)

    juce::AudioBuffer<float> dryBuffer { kMaxChannels, kMaxChunk };   // allocated once, here
    std::array<float, kMaxChunk> gainRamp {}, mixRamp {};

    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthCatProcessor)
};
