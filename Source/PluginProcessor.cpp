#include "PluginProcessor.h"
#include "DSP/Chain/GainModule.h"
#include "DSP/Saturation/SaturationModule.h"
#include "DSP/Dynamics/CompressorModule.h"
#include "DSP/Dynamics/TransientShaperModule.h"
#include "DSP/Limiter/LimiterModule.h"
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
    meterOverThreshold = apvts.getRawParameterValue (pid::meterOverThreshold);
    meterAutoReset     = apvts.getRawParameterValue (pid::meterAutoReset);

    jassert (bypassParameter != nullptr && inputGainDb != nullptr && outputGainDb != nullptr
            && meterOverThreshold != nullptr && meterAutoReset != nullptr);

    // Module IDs are part of the saved state: never rename them.
    // Saturation is warm-bypassed by default; all paths retain its fixed latency.
    chain.addModule ({ "input_gain",  "Input Gain",  Anchor::First, false }, std::make_unique<GainModule> (inputGainDb));
    chain.addModule ({ "saturation", "Saturation", Anchor::None, true },
                     std::make_unique<synthcat::dsp::SaturationModule> (apvts, activeSaturationFactor));
    chain.setBypassSource ("saturation", apvts.getRawParameterValue (pid::saturationBypass));
    auto compressor = std::make_unique<synthcat::dsp::CompressorModule> (apvts);
    compressorModule = compressor.get();
    chain.addModule ({ "compressor", "Compressor", Anchor::None, true }, std::move(compressor));
    chain.setBypassSource ("compressor", apvts.getRawParameterValue (pid::compressorBypass));
    auto transient = std::make_unique<synthcat::dsp::TransientShaperModule> (apvts);
    transientModule = transient.get();
    chain.addModule ({ "transient_shaper", "Transient Shaper", Anchor::None, true }, std::move(transient));
    chain.setBypassSource ("transient_shaper", apvts.getRawParameterValue (pid::transientBypass));
    chain.addModule ({ "output_gain", "Output Gain", Anchor::Last,  false }, std::make_unique<GainModule> (outputGainDb));
    // Final anchor follows output gain, so no gain stage can defeat the guard.
    // The aligned dry path preserves timing while the limiter is bypassed.
    auto limiter = std::make_unique<synthcat::dsp::LimiterModule> (
        apvts.getRawParameterValue (pid::limiterDrive),
        apvts.getRawParameterValue (pid::limiterOutputTrim),
        apvts.getRawParameterValue (pid::limiterCeiling),
        apvts.getRawParameterValue (pid::limiterRelease),
        apvts.getRawParameterValue (pid::limiterStereoLink),
        apvts.getRawParameterValue (pid::limiterLookahead));
    limiterModule = limiter.get();
    chain.addModule ({ "limiter", "Limiter", Anchor::Last, true }, std::move(limiter));
    chain.setBypassSource ("limiter", apvts.getRawParameterValue (pid::limiterBypass));
    chain.setGlobalBypassSource (apvts.getRawParameterValue (pid::globalBypass));
}

bool SynthCatProcessor::readLimiterHistory (synthcat::dsp::LimiterHistory::Snapshot& out, bool reusePrevious) const noexcept
{
    if(!processingStreamActive.load(std::memory_order_acquire)||limiterModule==nullptr)
    {out.count=0;return false;}
    if(!limiterModule->readHistory(out,reusePrevious)||!processingStreamActive.load(std::memory_order_acquire))
    {out.count=0;return false;}
    return true;
}

unsigned SynthCatProcessor::limiterOutputStatus() const noexcept
{
    return processingStreamActive.load(std::memory_order_acquire)&&limiterModule!=nullptr
        ?limiterModule->outputStatus():synthcat::dsp::ProcessingModule::Unavailable;
}

bool SynthCatProcessor::readCompressorHistory(synthcat::dynamics::CompressorHistory::Snapshot& out, bool reusePrevious) const noexcept
{
    if (processingStreamActive.load(std::memory_order_acquire) && compressorModule != nullptr
        && compressorModule->readHistory(out,reusePrevious) && processingStreamActive.load(std::memory_order_acquire)) return true;
    out.count=0; return false;
}

bool SynthCatProcessor::readCompressorTelemetry(synthcat::dynamics::CompressorTelemetry::Snapshot& out) const noexcept
{
    if (processingStreamActive.load(std::memory_order_acquire) && compressorModule != nullptr
        && compressorModule->readTelemetry(out) && processingStreamActive.load(std::memory_order_acquire)) return true;
    out = {}; return false;
}

bool SynthCatProcessor::readTransientHistory(synthcat::dynamics::TransientShaperHistory::Snapshot& out,bool reusePrevious) const noexcept
{
    if(processingStreamActive.load(std::memory_order_acquire)&&transientModule!=nullptr
        &&transientModule->readHistory(out,reusePrevious)&&processingStreamActive.load(std::memory_order_acquire))return true;
    out.count=0;return false;
}

bool SynthCatProcessor::readTransientTelemetry(synthcat::dynamics::TransientShaperTelemetry::Snapshot& out) const noexcept
{
    if (processingStreamActive.load(std::memory_order_acquire) && transientModule != nullptr
        && transientModule->readTelemetry(out) && processingStreamActive.load(std::memory_order_acquire)) return true;
    out = {}; return false;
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
    processingStreamActive.store(false,std::memory_order_release);
    const int channels = juce::jlimit (1, kMaxChannels, getTotalNumInputChannels());
    setMonitorMode (MonitorMode::Stereo);
    monitor.prepare (sampleRate);
    monitorActive.store (false, std::memory_order_release);
    chain.prepare (sampleRate, channels);
    metering.prepare (sampleRate, channels);
    analysis->prepare (sampleRate); // optional analysis; audio remains available if worker startup fails
    setLatencySamples (chain.getLatencySamples());          // total chain latency, reported to the host
    prepared = true;
    processingStreamActive.store(true,std::memory_order_release);
}

void SynthCatProcessor::releaseResources()
{
    processingStreamActive.store(false,std::memory_order_release);
    activeSaturationFactor.store (0, std::memory_order_release);
    prepared = false;
    setMonitorMode (MonitorMode::Stereo);
    monitor.reset();
    monitorActive.store (false, std::memory_order_release);
    analysis->stop();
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

    const auto count = static_cast<std::uint32_t> (totalSamples);
    analysis->begin (buffer.getReadPointer (0), numChannels == 2 ? buffer.getReadPointer (1) : nullptr, count);
    chain.process (buffer.getArrayOfWritePointers(), numChannels, totalSamples);
    analysis->finish (buffer.getReadPointer (0), numChannels == 2 ? buffer.getReadPointer (1) : nullptr, count);

    // Metering: strictly read-only analysis of the master, before temporary audition.
    metering.setOverThresholdDb (meterOverThreshold->load (std::memory_order_relaxed));
    if (auto* hostPlayHead = getPlayHead())
        if (const auto position = hostPlayHead->getPosition())
        {
            const bool playing = position->getIsPlaying();
            if (playing && ! wasPlaying && meterAutoReset->load (std::memory_order_relaxed) >= 0.5f)
                metering.requestReset();
            wasPlaying = playing;
        }
    metering.process (buffer.getArrayOfReadPointers(), numChannels, totalSamples);

    float outPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        outPeak = juce::jmax (outPeak, buffer.getMagnitude (ch, 0, totalSamples));
    outputPeak.update (outPeak);

    // Audition is last: PRE/POST, loudness and gain meters remain master measurements.
    // Offline renders which the host identifies as such must never include audition.
    if (isNonRealtime() || numChannels != 2)
    {
        setMonitorMode (MonitorMode::Stereo);
        monitor.reset();
    }
    else
    {
        if (bypassParameter != nullptr && bypassParameter->get())
            setMonitorMode (MonitorMode::Stereo);
        monitor.process (buffer.getWritePointer (0), buffer.getWritePointer (1), totalSamples, getMonitorMode());
    }
    monitorActive.store (monitor.active(), std::memory_order_release);
}

juce::AudioProcessorEditor* SynthCatProcessor::createEditor()
{
    return new SynthCatEditor (*this);
}

synthcat::state::AnalysisSettings SynthCatProcessor::getAnalysisSettings() const noexcept
{
    synthcat::state::AnalysisSettings a;
    const auto config = analysisConfiguration();
    a.fftSize = static_cast<int> (config & 0xffffu);
    a.window = static_cast<int> (synthcat::dsp::AnalysisWorker::windowFromConfig (config));
    a.smooth = (config & synthcat::dsp::AnalysisWorker::smoothBit) != 0;
    a.display = getDisplayPreferences();
    a.analysisVisible = getAnalysisVisible();
    return a;
}

void SynthCatProcessor::setAnalysisSettings (synthcat::state::AnalysisSettings settings) noexcept
{
    const auto a = settings.sanitised();
    requestAnalysisConfiguration (static_cast<std::uint32_t> (a.fftSize), a.smooth,
                                  static_cast<synthcat::dsp::AnalysisWindow> (a.window));
    setDisplayPreferences (a.display);
    setAnalysisVisible (a.analysisVisible);
}

void SynthCatProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = synthcat::state::serialise (apvts.copyState(), chain.getRequestedOrder(), getAnalysisSettings()))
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

    setMonitorMode (MonitorMode::Stereo);
    setAnalysisSettings (parsed->analysis);
    resetAnalysisPeaks();
    // Supply missing values before APVTS connects its adapters to the new tree.
    // Older projects must never inherit a live enabled dynamics module. APVTS PARAM values are denormalised, unlike host automation.
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! parsed->parameters.getChildWithProperty ("id", withId->paramID).isValid())
            {
                juce::ValueTree value ("PARAM");
                value.setProperty ("id", withId->paramID, nullptr);
                value.setProperty ("value", withId->convertFrom0to1 (withId->getDefaultValue()), nullptr);
                parsed->parameters.appendChild (value, nullptr);
            }
    apvts.replaceState (parsed->parameters);

    // A missing CHAIN node (state from 0.1.0) restores the default order. Unknown, duplicate or
    // missing ids and anchor violations are repaired inside restoreOrder().
    chain.restoreOrder (parsed->hasChainOrder ? parsed->chainOrder : juce::StringArray());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SynthCatProcessor();
}
