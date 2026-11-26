#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double kSmoothingSeconds = 0.020;

}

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

    bypassParameter = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (pid::globalBypass));
    inputGainDb     = apvts.getRawParameterValue (pid::inputGain);
    outputGainDb    = apvts.getRawParameterValue (pid::outputGain);

    jassert (bypassParameter != nullptr && inputGainDb != nullptr && outputGainDb != nullptr);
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
    const auto toGain = [] (float db) { return juce::Decibels::decibelsToGain (db); };

    inputGain.reset  (sampleRate, kSmoothingSeconds);
    outputGain.reset (sampleRate, kSmoothingSeconds);
    bypassMix.reset  (sampleRate, kSmoothingSeconds);

    // Start exactly at the current parameter values (important after state restore).
    inputGain.setCurrentAndTargetValue  (toGain (inputGainDb->load()));
    outputGain.setCurrentAndTargetValue (toGain (outputGainDb->load()));
    bypassMix.setCurrentAndTargetValue  (bypassParameter->get() ? 1.0f : 0.0f);

    dryBuffer.clear();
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

    inputGain.setTargetValue  (juce::Decibels::decibelsToGain (inputGainDb->load()));
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (outputGainDb->load()));
    bypassMix.setTargetValue  (bypassParameter->get() ? 1.0f : 0.0f);

    for (int pos = 0; pos < totalSamples; pos += kMaxChunk)
        processChunk (buffer, pos, juce::jmin (kMaxChunk, totalSamples - pos), numChannels);
}

void SynthCatProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int n, int numChannels) noexcept
{
    float inPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        inPeak = juce::jmax (inPeak, buffer.getMagnitude (ch, start, n));
    inputPeak.update (inPeak);

    const bool smoothing = inputGain.isSmoothing() || outputGain.isSmoothing() || bypassMix.isSmoothing();

    if (! smoothing)
    {
        // Steady state: no per-sample work, and unity gain leaves the audio bit-exact.
        const float gain = inputGain.getTargetValue() * outputGain.getTargetValue();
        const bool  bypassed = bypassMix.getTargetValue() >= 0.5f;

        if (! bypassed && ! juce::exactlyEqual (gain, 1.0f))
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.applyGain (ch, start, n, gain);
    }
    else
    {
        for (int ch = 0; ch < numChannels; ++ch)
            dryBuffer.copyFrom (ch, 0, buffer, ch, start, n);

        for (int i = 0; i < n; ++i)
        {
            gainRamp[(size_t) i] = inputGain.getNextValue() * outputGain.getNextValue();
            mixRamp[(size_t) i]  = bypassMix.getNextValue();
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* dry = dryBuffer.getReadPointer (ch);
            float* out       = buffer.getWritePointer (ch, start);

            for (int i = 0; i < n; ++i)
            {
                const float mix = mixRamp[(size_t) i];
                out[i] = dry[i] * mix + (dry[i] * gainRamp[(size_t) i]) * (1.0f - mix);
            }
        }
    }

    float outPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        outPeak = juce::jmax (outPeak, buffer.getMagnitude (ch, start, n));
    outputPeak.update (outPeak);
}

juce::AudioProcessorEditor* SynthCatProcessor::createEditor()
{
    return new SynthCatEditor (*this);
}

void SynthCatProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", synthcat::params::kStateVersion, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SynthCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SynthCatProcessor();
}
