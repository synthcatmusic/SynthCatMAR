#include "PluginProcessor.h"
#include "DSP/Chain/GainModule.h"
#include "DSP/Saturation/SaturationModule.h"
#include "DSP/Dynamics/CompressorModule.h"
#include "DSP/Dynamics/TransientShaperModule.h"
#include "DSP/Dynamics/ThreeBandModule.h"
#include "DSP/Limiter/LimiterModule.h"
#include "PluginEditor.h"
#include "State/PluginState.h"
#include <locale>
#include <sstream>

SynthCatProcessor::BusesProperties SynthCatProcessor::makeBuses()
{
    return BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

SynthCatProcessor::SynthCatProcessor(ExperimentalMultiband multiband)
    : juce::AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "SYNTHCAT_STATE", synthcat::params::createLayout(multiband != ExperimentalMultiband::disabled, multiband == ExperimentalMultiband::minimumPhase, multiband == ExperimentalMultiband::selectable))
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
    if (multiband != ExperimentalMultiband::disabled)
    {
        using Module = synthcat::dsp::ThreeBandModule;
        const auto mode = multiband == ExperimentalMultiband::linearPhase ? Module::Mode::linearPhase : Module::Mode::minimumPhase;
        auto module=std::make_unique<Module>(mode, apvts, multiband == ExperimentalMultiband::selectable);
        multibandModule=module.get();
        chain.addModule ({ "multiband", "Multiband", Anchor::None, true }, std::move(module));
        chain.setBypassSource ("multiband", apvts.getRawParameterValue (pid::multibandBypass));
    }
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

int SynthCatProcessor::activeMultibandPhase() const noexcept
{
    if (!processingStreamActive.load(std::memory_order_acquire) || !multibandModule) return -1;
    const int phase=multibandModule->activePhase();
    return processingStreamActive.load(std::memory_order_acquire)?phase:-1;
}

int SynthCatProcessor::activeMultibandLatencyPolicy() const noexcept
{
    if (!processingStreamActive.load(std::memory_order_acquire) || !multibandModule) return -1;
    const int policy=multibandModule->activeLatencyPolicy();
    return processingStreamActive.load(std::memory_order_acquire)?policy:-1;
}

bool SynthCatProcessor::readMultibandHistory(synthcat::dynamics::ThreeBandHistory::Snapshot& out,bool reusePrevious) const noexcept
{
    if(processingStreamActive.load(std::memory_order_acquire)&&multibandModule
        &&multibandModule->readHistory(out,reusePrevious)&&processingStreamActive.load(std::memory_order_acquire))return true;
    out.count=0;return false;
}

bool SynthCatProcessor::readMultibandTelemetry(synthcat::dynamics::ThreeBandHistory::Latest& out) const noexcept
{
    if(processingStreamActive.load(std::memory_order_acquire)&&multibandModule
        &&multibandModule->readTelemetry(out)&&processingStreamActive.load(std::memory_order_acquire))return true;
    out={};return false;
}

bool SynthCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.inputBuses.size() != 2 || layouts.outputBuses.size() != 1)
        return false;
    const auto& aux = layouts.inputBuses[1];
    if (! aux.isDisabled() && aux != juce::AudioChannelSet::mono() && aux != juce::AudioChannelSet::stereo())
        return false;
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();

    if (in != out)
        return false;

    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void SynthCatProcessor::prepareToPlay (double sampleRate, int /*maximumExpectedSamplesPerBlock*/)
{
    processingStreamActive.store(false,std::memory_order_release);
    const int channels = juce::jlimit (1, kMaxChannels, getMainBusNumInputChannels());
    setMonitorMode (MonitorMode::Stereo);
    monitor.prepare (sampleRate);
    monitorActive.store (false, std::memory_order_release);
    chain.prepare (sampleRate, channels);
    metering.prepare (sampleRate, channels);
    analysis->prepare (sampleRate); // optional analysis; audio remains available if worker startup fails
    const int latency=chain.getLatencySamples();
    setLatencySamples (latency); // total chain latency, reported to the host
    const double hundredths=sampleRate>0.0?100000.0*latency/sampleRate:0.0;
    const auto displayMs=static_cast<std::uint64_t>(std::llround(std::clamp(hundredths,0.,4294967295.)));
    latencyDisplay.store((displayMs<<32)|static_cast<std::uint32_t>(latency),std::memory_order_release);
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
    const int numChannels = getMainBusNumInputChannels();
    // JUCE's process buffer packs input buses in bus order. The main input and
    // output are always the same mono/stereo layout; auxiliary-only channels
    // are read-only and must never be cleared or treated as output channels.
    if (! prepared || numChannels <= 0 || numChannels > kMaxChannels
        || buffer.getNumChannels() < numChannels || totalSamples <= 0)
        return;

    const int auxChannels = getChannelCountOfBus (true, 1);
    synthcat::dsp::SidechainHistory::Input external;
    if (auxChannels > 0 && auxChannels <= 2)
    {
        const int offset = getChannelIndexInProcessBlockBuffer (true, 1, 0);
        if (offset >= numChannels && offset <= buffer.getNumChannels() - auxChannels)
        {
            external.left = buffer.getReadPointer (offset);
            if (auxChannels == 2)
                external.right = buffer.getReadPointer (offset + 1);
        }
    }

    float inPeak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        inPeak = juce::jmax (inPeak, buffer.getMagnitude (ch, 0, totalSamples));
    inputPeak.update (inPeak);

    const auto count = static_cast<std::uint32_t> (totalSamples);
    analysis->begin (buffer.getReadPointer (0), numChannels == 2 ? buffer.getReadPointer (1) : nullptr, count);
    chain.process (buffer.getArrayOfWritePointers(), numChannels, totalSamples, external);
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
    // Canonicalise known parameters before APVTS connects its adapters to the tree.
    // JUCE accepts duplicate IDs (last wins), even on non-PARAM children during
    // replaceState, and its var conversion accepts malformed strings/NaN.
    // Keep the first PARAM, default invalid/missing values, clamp finite values.
    // Preserve unknown IDs for best-effort loading of newer state versions.
    // State callbacks are not part of the real-time processing path.
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            juce::ValueTree value;
            for (int i = 0; i < parsed->parameters.getNumChildren();)
            {
                auto child = parsed->parameters.getChild (i);
                if (child.getProperty ("id").toString() != withId->paramID)
                {
                    ++i;
                    continue;
                }
                if (value.isValid() || ! child.hasType ("PARAM"))
                    parsed->parameters.removeChild (i, nullptr);
                else
                {
                    value = child;
                    ++i;
                }
            }
            if (! value.isValid())
            {
                value = juce::ValueTree ("PARAM");
                value.setProperty ("id", withId->paramID, nullptr);
                parsed->parameters.appendChild (value, nullptr);
            }
            const auto& range = withId->getNormalisableRange();
            const auto text = value.getProperty ("value").toString().trim();
            double number = 0.;
            bool valid = false;
            // Bound parsing work for corrupted numeric fields, and use a locale-
            // independent parser with full consumption (including exponent notation).
            if (text.isNotEmpty() && text.length() <= 128)
            {
                std::istringstream input (text.toStdString());
                input.imbue (std::locale::classic());
                input >> number;
                valid = ! input.fail() && input.eof() && std::isfinite (number);
            }
            if (! valid)
                value.setProperty ("value", withId->convertFrom0to1 (withId->getDefaultValue()), nullptr);
            else if (number < range.start || number > range.end)
                value.setProperty ("value", std::clamp (number, double (range.start), double (range.end)), nullptr);
        }
    apvts.replaceState (parsed->parameters);

    // A missing CHAIN node (state from 0.1.0) restores the default order. Unknown, duplicate or
    // missing ids and anchor violations are repaired inside restoreOrder().
    chain.restoreOrder (parsed->hasChainOrder ? parsed->chainOrder : juce::StringArray());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
#if SYNTHCAT_EXPERIMENTAL_MULTIBAND_MODE == 1
    return new SynthCatProcessor(SynthCatProcessor::ExperimentalMultiband::minimumPhase);
#elif SYNTHCAT_EXPERIMENTAL_MULTIBAND_MODE == 2
    return new SynthCatProcessor(SynthCatProcessor::ExperimentalMultiband::linearPhase);
#elif SYNTHCAT_EXPERIMENTAL_MULTIBAND_MODE == 3
    return new SynthCatProcessor(SynthCatProcessor::ExperimentalMultiband::selectable);
#else
    return new SynthCatProcessor();
#endif
}
