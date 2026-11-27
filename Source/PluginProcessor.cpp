#include "PluginProcessor.h"
#include "DSP/Chain/GainModule.h"
#include "PluginEditor.h"
#include "State/PluginState.h"

SynthCatProcessor::BusesProperties SynthCatProcessor::makeBuses()
{
    return BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

SynthCatProcessor::SynthCatProcessor()
    : juce::AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "SYNTHCAT_STATE", synthcat::params::createLayout())
{
    namespace pid = synthcat::params::id;
    using synthcat::dsp::Anchor;
    using synthcat::dsp::GainModule;

    bypassParameter = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (pid::globalBypass));
    inputGainDb     = apvts.getRawParameterValue (pid::inputGain);
    outputGainDb    = apvts.getRawParameterValue (pid::outputGain);

    jassert (bypassParameter != nullptr && inputGainDb != nullptr && outputGainDb != nullptr);

    // Module IDs are part of the saved state: never rename them.
    // Phase 2 ships only the two anchored gain stages. Further modules (saturation, dynamics,
    // limiter, ...) are registered here as they are implemented in later phases.
    chain.addModule ({ "input_gain",  "Input Gain",  Anchor::First, false }, std::make_unique<GainModule> (inputGainDb));
    chain.addModule ({ "output_gain", "Output Gain", Anchor::Last,  false }, std::make_unique<GainModule> (outputGainDb));
    chain.setGlobalBypassSource (apvts.getRawParameterValue (pid::globalBypass));
}

bool SynthCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();

    if (in != out)
        return false;

    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void SynthCatProcessor::prepareToPlay (double sampleRate, int /*maximumExpectedSamplesPerBlock*/)
{
    chain.prepare (sampleRate, juce::jlimit (1, kMaxChannels, getTotalNumInputChannels()));
    setLatencySamples (chain.getLatencySamples());          // total chain latency, reported to the host
    prepared = true;
}

void SynthCatProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalSamples = buffer.getNumSamples();
    const int numChannels  = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels(), kMaxChannels);

    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, totalSamples);

    if (! prepared || numChannels == 0 || totalSamples == 0)
        return;                                         // pass-through until the host prepares us

    float inPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        inPeak = juce::jmax (inPeak, buffer.getMagnitude (ch, 0, totalSamples));
    inputPeak.update (inPeak);

    chain.process (buffer.getArrayOfWritePointers(), numChannels, totalSamples);

    float outPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        outPeak = juce::jmax (outPeak, buffer.getMagnitude (ch, 0, totalSamples));
    outputPeak.update (outPeak);
}

juce::AudioProcessorEditor* SynthCatProcessor::createEditor()
{
    return new SynthCatEditor (*this);
}

void SynthCatProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = synthcat::state::serialise (apvts.copyState(), chain.getRequestedOrder()))
        copyXmlToBinary (*xml, destData);
}

void SynthCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    auto parsed = synthcat::state::parse (*xml, apvts.state.getType());
    if (! parsed.has_value())
        return;

    apvts.replaceState (parsed->parameters);

    // A missing CHAIN node (state from 0.1.0) restores the default order. Unknown, duplicate or
    // missing ids and anchor violations are repaired inside restoreOrder().
    chain.restoreOrder (parsed->hasChainOrder ? parsed->chainOrder : juce::StringArray());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SynthCatProcessor();
}
