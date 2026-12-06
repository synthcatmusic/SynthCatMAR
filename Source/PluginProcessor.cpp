#include "PluginProcessor.h"
#include "DSP/Chain/GainModule.h"
#include "DSP/EQ/EQHostModule.h"
#include "DSP/Saturation/SaturationModule.h"
#include "DSP/Dynamics/CompressorModule.h"
#include "DSP/Dynamics/TransientShaperModule.h"
#include "DSP/Dynamics/ThreeBandModule.h"
#include "DSP/Limiter/LimiterModule.h"
#include "PluginEditor.h"
#include "State/PluginState.h"
#include "State/ParameterCanonicalisation.h"
#include "Presets/EQPresetState.h"
#include "GUI/Modules/FineQMatchSession.h"

SynthCatProcessor::BusesProperties SynthCatProcessor::makeBuses()
{
    return BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

SynthCatProcessor::SynthCatProcessor(ExperimentalMultiband multiband, bool experimentalEQ, bool fixedEQ, bool automaticEQ, int defaultEQBudgetChoice)
    : juce::AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "SYNTHCAT_STATE", synthcat::params::createLayout(multiband != ExperimentalMultiband::disabled, multiband == ExperimentalMultiband::minimumPhase, multiband == ExperimentalMultiband::selectable, experimentalEQ || fixedEQ || automaticEQ, fixedEQ || automaticEQ, automaticEQ, defaultEQBudgetChoice))
{
    namespace pid = synthcat::params::id;
    using synthcat::dsp::Anchor;
    using synthcat::dsp::GainModule;

    bypassParameter = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (pid::globalBypass));
    inputGainDb     = apvts.getRawParameterValue (pid::inputGain);
    outputGainDb    = apvts.getRawParameterValue (pid::outputGain);
    meterOverThreshold = apvts.getRawParameterValue (pid::meterOverThreshold);
    meterAutoReset     = apvts.getRawParameterValue (pid::meterAutoReset);

    if(automaticEQ){
        static_assert(soloNone==synthcat::eq::slotCount);
        soloEQBypass=apvts.getRawParameterValue(synthcat::eq::hostBypassId);
        for(unsigned i=0;i<soloNone;++i){
            using namespace synthcat::eq;
            soloBands[i]={apvts.getRawParameterValue(bandParameterId(i,enabled)),apvts.getRawParameterValue(bandParameterId(i,hz)),apvts.getRawParameterValue(bandParameterId(i,q)),apvts.getRawParameterValue(bandParameterId(i,shape))};
        }
    }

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
    if (experimentalEQ || fixedEQ || automaticEQ)
    {
        auto module = std::make_unique<synthcat::dsp::EQHostModule>(apvts, fixedEQ, automaticEQ);
        auto* candidate = module.get();
        if (chain.addModule ({ "eq", "Equalizer (experimental)", Anchor::None, true }, std::move(module)) >= 0)
        {
            eqModule = candidate;
            chain.setBypassSource ("eq", apvts.getRawParameterValue (synthcat::eq::hostBypassId));
        }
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

bool SynthCatProcessor::startBandSolo(unsigned slot) noexcept
{
    if(slot>=soloNone||!eqStreamActive()||isNonRealtime()||!soloEQBypass||soloEQBypass->load()!=0.f||
       (bypassParameter&&bypassParameter->get())||getMonitorMode()!=MonitorMode::Stereo||monitorIsActive())return false;
    const auto& b=soloBands[slot];
    if(!b.enabled||!b.hz||!b.q||!b.shape||b.enabled->load()!=1.f)return false;
    soloRequested.store(slot,std::memory_order_release);return true;
}

bool SynthCatProcessor::readEQDisplay(synthcat::eq::EQDisplaySnapshot& out) noexcept
{ return processingStreamActive.load(std::memory_order_acquire) && eqModule && eqModule->tryReadDisplay(out) && processingStreamActive.load(std::memory_order_acquire); }

void SynthCatProcessor::selectEQSpectralDetail(unsigned slot) noexcept
{ if(eqModule) eqModule->selectSpectralDetail(slot); }

bool SynthCatProcessor::readEQProgramme(synthcat::eq::EQProgrammeFrame& out) noexcept
{ return eqStreamActive() && eqModule && eqModule->tryReadProgramme(out) && eqStreamActive(); }

void SynthCatProcessor::setEQProgrammeEnabled(bool enabled) noexcept
{ if(eqModule) eqModule->setProgrammeEnabled(enabled); }

std::uint64_t SynthCatProcessor::eqProgrammeToken() const noexcept
{ return eqModule ? eqModule->programmeToken() : 0; }

std::uint64_t SynthCatProcessor::eqProgrammeEpoch() const noexcept
{ return eqModule ? eqModule->programmeEpoch() : 0; }

int SynthCatProcessor::eqControlStatus() const noexcept
{ return eqModule ? static_cast<int>(eqModule->getStatus()) : -1; }

unsigned SynthCatProcessor::eqAppliedRevision() const noexcept
{ return eqModule ? eqModule->appliedRevision() : 0u; }

unsigned SynthCatProcessor::eqAcceptedRevision() const noexcept
{ return eqModule ? eqModule->acceptedRevision() : 0u; }
unsigned SynthCatProcessor::eqRequestedBankRevision() const noexcept
{ return eqModule ? eqModule->requestedBankRevision() : 0u; }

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

synthcat::dynamics::CompressorLookaheadStatus SynthCatProcessor::compressorLookaheadStatus() const noexcept
{
    if (!processingStreamActive.load(std::memory_order_acquire)||!compressorModule)return {};
    const auto status=compressorModule->lookaheadStatus();
    return processingStreamActive.load(std::memory_order_acquire)?status:synthcat::dynamics::CompressorLookaheadStatus{};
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

bool SynthCatProcessor::readCompressorDetectorTelemetry(synthcat::dynamics::CompressorDetectorTelemetry::Snapshot& out) const noexcept
{
    if (processingStreamActive.load(std::memory_order_acquire) && compressorModule != nullptr
        && compressorModule->readDetectorTelemetry(out) && processingStreamActive.load(std::memory_order_acquire)) return true;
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
    stopBandSolo();bandAudition.prepare(sampleRate);soloActive.store(false,std::memory_order_release);
    monitorActive.store (false, std::memory_order_release);
    if(auto* b=apvts.getRawParameterValue(synthcat::eq::hostBudgetId)){const auto value=b->load();eqPreparedBudgetChoice.store(std::isfinite(value)&&value>=0&&value<=3?static_cast<unsigned>(value):4u,std::memory_order_release);}
    chain.prepare (sampleRate, channels);
    eqPreparedReserve.store(eqModule ? unsigned(eqModule->getLatencySamples()) : 0u,std::memory_order_release);
    metering.prepare (sampleRate, channels);
    analysis->prepare (sampleRate, apvts.getParameter(synthcat::eq::hostBudgetId)!=nullptr); // optional analysis; Match capture only in automatic EQ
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
    stopBandSolo();bandAudition.reset();soloActive.store(false,std::memory_order_release);
    monitorActive.store (false, std::memory_order_release);
    analysis->stop();
    if (eqModule) eqModule->stopControl();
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
    const auto gainCommand=eqModule?eqModule->getAutoGainCommand():0;
    const bool matchRequested=analysis->matchCaptureRequested();
    bool capturePlaying=true; // Without host metadata only callback continuity is known.
    std::optional<std::int64_t> capturePosition;
    if(matchRequested||(gainCommand&1u))
        if(auto* hostPlayHead=getPlayHead())
            if(const auto position=hostPlayHead->getPosition()){
                capturePlaying=position->getIsPlaying();
                if(const auto sample=position->getTimeInSamples())capturePosition=*sample;
            }
    if(matchRequested)
        analysis->captureMatchInput(buffer.getReadPointer(0),numChannels==2?buffer.getReadPointer(1):nullptr,
                                    external.left,external.right,count,isNonRealtime(),capturePlaying,capturePosition);
    if(eqModule)
        eqModule->observeAutoGainTransport(gainCommand,count,capturePlaying&&!isNonRealtime()&&
            !(bypassParameter&&bypassParameter->get())&&!chain.isTransitioning(),capturePosition);
    analysis->begin (buffer.getReadPointer (0), numChannels == 2 ? buffer.getReadPointer (1) : nullptr, count, isNonRealtime());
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
    // No audition during host-declared offline rendering or either bypass.
    if(isNonRealtime()||(bypassParameter&&bypassParameter->get())||!soloEQBypass||soloEQBypass->load()!=0.f||getMonitorMode()!=MonitorMode::Stereo||monitor.active()){
        stopBandSolo();bandAudition.reset();
    }else{
        const auto slot=soloRequested.load(std::memory_order_acquire);
        bool listen=false;double frequency=0.,quality=0.;
        auto region=synthcat::dsp::AuditionRegion::band;
        if(slot<soloNone){const auto& b=soloBands[slot];
            listen=b.enabled&&b.hz&&b.q&&b.shape&&b.enabled->load()==1.f;
            if(listen){
                frequency=b.hz->load();quality=b.q->load();const auto shape=b.shape->load();
                listen=std::isfinite(frequency)&&frequency>0.&&std::isfinite(quality)&&quality>0.&&std::isfinite(shape)&&shape>=0.f&&shape<=9.f&&std::floor(shape)==shape;
                if(listen)region=synthcat::dsp::auditionRegion(static_cast<unsigned>(shape));
            }
            if(!listen)stopBandSolo();
        }
        bandAudition.process(buffer.getWritePointer(0),numChannels==2?buffer.getWritePointer(1):nullptr,totalSamples,listen,frequency,quality,region);
    }
    soloActive.store(bandAudition.active(),std::memory_order_release);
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

std::uint64_t SynthCatProcessor::requestEQAutoGain() noexcept{return eqModule&&eqStreamActive()?eqModule->requestAutoGain():0;}
void SynthCatProcessor::cancelEQAutoGain() noexcept{if(eqModule)eqModule->cancelAutoGain();}
std::uint64_t SynthCatProcessor::eqAutoGainCommand() const noexcept{return eqModule?eqModule->getAutoGainCommand():0;}
bool SynthCatProcessor::readEQAutoGain(synthcat::eq::EQAutoGain::Result& out) noexcept{return eqModule&&eqStreamActive()&&eqModule->readAutoGain(out);}
bool SynthCatProcessor::setEQAutoGainDb(float db)
{
    auto* p=apvts.getParameter(synthcat::eq::hostAutoGainId);
    if(!p||!std::isfinite(db)||std::abs(db)>12.f)return false;
    const float value=p->convertTo0to1(db);
    if(p->getValue()==value)return true;
    auto batch=parameterHistory.batch();p->beginChangeGesture();p->setValueNotifyingHost(value);p->endChangeGesture();return true;
}
bool SynthCatProcessor::applyMeasuredEQAutoGain(std::uint64_t token)
{
    synthcat::eq::EQAutoGain::Result result;
    return token!=0&&readEQAutoGain(result)&&result.token==token&&result.status==synthcat::eq::EQAutoGain::Status::complete&&setEQAutoGainDb(float(result.db));
}
float SynthCatProcessor::getEQAutoGainDb() const noexcept{const auto* raw=apvts.getRawParameterValue(synthcat::eq::hostAutoGainId);return raw?raw->load(std::memory_order_relaxed):0.f;}

juce::Result SynthCatProcessor::prepareMatchRequest(double strength,std::size_t maxBands,synthcat::gui::fineq::MatchRequest& out)
{
    using namespace synthcat::eq;
    namespace fq=synthcat::gui::fineq;
    out={};
    EQPresetState before;MatchCapture::Snapshot snapshot;
    if(!eqStreamActive()||!captureEQPreset(apvts,before))return juce::Result::fail("FineQ unavailable");
    readMatchCapture(snapshot);
    HostControls defaults;
    for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<fieldCount;++j){
        auto* p=apvts.getParameter(bandParameterId(i,j));
        if(!p)return juce::Result::fail("Missing EQ parameter");
        defaults.bands[i][j]=p->convertFrom0to1(p->getDefaultValue());
        if(p->getValue()==p->getDefaultValue()&&p->convertTo0to1(before.controls.base.bands[i][j])==p->getDefaultValue())
            defaults.bands[i][j]=before.controls.base.bands[i][j];
    }
    const auto result=fq::makeMatchRequest(snapshot,matchCaptureCommand(),before.controls,before.bypass,getSampleRate(),
                    unsigned(getMainBusNumInputChannels()),strength,maxBands,defaults,out);
    if(result==fq::Result::unsupported)return juce::Result::fail("EQ Match requires active Minimum phase EQ");
    if(result!=fq::Result::ok)return juce::Result::fail("Capture both valid profiles at the current sample rate");
    return juce::Result::ok();
}

juce::Result SynthCatProcessor::applyMatchProposal(const synthcat::gui::fineq::MatchProposal& proposal)
{
    using namespace synthcat::eq;
    namespace fq=synthcat::gui::fineq;
    if(proposal.result!=fq::Result::ok)return juce::Result::fail("Invalid EQ Match proposal");
    const auto& r=proposal.request;
    EQPresetState current;MatchCapture::Snapshot snapshot;
    if(!eqStreamActive()||getSampleRate()!=r.source.rate||unsigned(getMainBusNumInputChannels())!=r.channels||
       !captureEQPreset(apvts,current)||current.bypass!=r.bypass||!fq::sameState(current.controls,r.before))
        return juce::Result::fail("EQ changed; calculate a new match");
    readMatchCapture(snapshot);
    if(!fq::matchCaptureCurrent(r,snapshot,matchCaptureCommand()))return juce::Result::fail("Captures changed; calculate a new match");
    fq::State next;fq::Selection slots;fq::MatchFit actual;
    if(fq::proposeMatchBands(r,proposal.fit,next,slots,actual)!=fq::Result::ok||slots!=proposal.added||!fq::sameState(next,proposal.after))
        return juce::Result::fail("Invalid match transaction");
    if(matchCaptureCommand()!=r.command)return juce::Result::fail("Capture changed");
    if(slots.none())return juce::Result::ok();
    // Existing EQ preset transaction checks current state and latency reserve,
    // groups host gestures in one global history batch; no auto gain write.
    return applyEQPreset({next,current.bypass,current.autoGainDb},&current);
}

juce::Result SynthCatProcessor::applyEQPreset(const synthcat::eq::EQPresetState& preset,const synthcat::eq::EQPresetState* expected,
                                               std::vector<juce::RangedAudioParameter*>* ongoingGestures)
{
    using namespace synthcat::eq;
    auto* budget=apvts.getRawParameterValue(hostBudgetId);
    if(!budget||!eqModule)return juce::Result::fail("Automatic EQ unavailable");
    const auto choice=budget->load();
    if(!std::isfinite(choice)||choice<0||choice>=float(reservedBudgets.size())||std::floor(choice)!=choice)return juce::Result::fail("Invalid EQ reserve");
    // While prepared, the actual reserved latency is authoritative. When stopped,
    // minimum policy may allocate the required delay on the next prepare.
    if(eqStreamActive()&&(eqAcceptedRevision()==0||eqPreparedBudgetChoice.load(std::memory_order_acquire)!=unsigned(choice)))return juce::Result::fail("EQ reserve or motor needs prepare");
    const unsigned reserve=eqStreamActive()?eqPreparedReserve.load(std::memory_order_acquire):choice==0?AutomaticEQBridge::maxBudget:reservedBudgets[unsigned(choice)];
    const double sr=getSampleRate()>0?getSampleRate():48000.;
    std::vector<EQPresetWrite> writes;
    const auto stillCurrent=[&]{
        if(!expected)return true;
        EQPresetState current;
        return captureEQPreset(apvts,current)&&current.bypass==expected->bypass&&current.autoGainDb==expected->autoGainDb&&
            current.controls.base==expected->controls.base&&current.controls.global==expected->controls.global&&current.controls.spectral==expected->controls.spectral&&current.controls.nodeModes==expected->controls.nodeModes;
    };
    if(!stillCurrent())return juce::Result::fail("EQ changed; retry edit");
    auto result=planEQPreset(apvts,preset,sr,unsigned(getMainBusNumInputChannels()),reserve,writes,expected!=nullptr);
    if(result.failed())return result;
    synthcat::dsp::EQHostModule::StateRestoreScope restoring(eqModule);
    if(!stillCurrent())return juce::Result::fail("EQ changed; retry edit");
    auto batch=parameterHistory.batch();
    if(ongoingGestures)ongoingGestures->reserve(ongoingGestures->size()+writes.size());
    for(const auto& w:writes){
        if(ongoingGestures){
            if(std::find(ongoingGestures->begin(),ongoingGestures->end(),w.parameter)!=ongoingGestures->end())continue;
            ongoingGestures->push_back(w.parameter);
        }
        w.parameter->beginChangeGesture();
    }
    for(const auto& w:writes)w.parameter->setValueNotifyingHost(w.normalised);
    if(!ongoingGestures)for(const auto& w:writes)w.parameter->endChangeGesture();
    return juce::Result::ok();
}

bool SynthCatProcessor::replayParameterEdit(bool redo)
{
    using namespace synthcat::eq;
    using Snapshot=synthcat::state::ParameterEditHistory::Snapshot;
    const auto result=parameterHistory.replay(redo,[&](const Snapshot& target,const Snapshot& expected){
        const auto& parameters=getParameters();
        if(target.size()!=std::size_t(parameters.size())||!parameterHistory.matches(expected))return false;
        EQPresetState currentEQ,nextEQ;
        std::vector<bool> eqFields(target.size(),false);
        bool eqChanged=false;
        if(apvts.getParameter(hostBudgetId)){
            if(!captureEQPreset(apvts,currentEQ))return false;
            nextEQ=currentEQ;
            if(!visitEQPreset(nextEQ,[&](const juce::String& id,float& value){
                auto* param=apvts.getParameter(id);if(!param)return false;
                const auto i=std::size_t(param->getParameterIndex());if(i>=target.size()||value!=expected[i])return false;
                eqFields[i]=true;eqChanged|=value!=target[i];value=target[i];return true;
            }))return false;
        }
        std::vector<EQPresetWrite> other;
        for(std::size_t i=0;i<target.size();++i){
            if(eqFields[i]||target[i]==expected[i])continue;
            auto* p=dynamic_cast<juce::RangedAudioParameter*>(parameters[int(i)]);if(!p)return false;
            const auto v=synthcat::state::ParameterEditHistory::usesRawSnapshot(*p)?p->convertTo0to1(target[i]):target[i];
            if(!std::isfinite(v)||v<0.f||v>1.f)return false;
            other.push_back({p,v});
        }
        if(!parameterHistory.matches(expected))return false;
        // Don't partially replay a compound EQ/other edit if the EQ reserve
        // or channel topology could reject it. Normal GUI gestures are local.
        if(eqChanged)return other.empty()&&applyEQPreset(nextEQ,&currentEQ).wasOk();
        for(const auto& w:other)w.parameter->beginChangeGesture();
        for(const auto& w:other)w.parameter->setValueNotifyingHost(w.normalised);
        for(const auto& w:other)w.parameter->endChangeGesture();
        return true;
    });
    return result==synthcat::state::ParameterEditHistory::Result::applied;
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

    parameterHistory.invalidate();
    cancelMatchCapture();
    if(eqModule)eqModule->cancelAutoGain();
    stopBandSolo();
    setMonitorMode (MonitorMode::Stereo);
    setAnalysisSettings (parsed->analysis);
    resetAnalysisPeaks();
    // Build the known schema once; keep unknown IDs for newer state versions.
    std::vector<synthcat::state::ParameterSpec> specs;
    specs.reserve(static_cast<size_t>(getParameters().size()));
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto& range = withId->getNormalisableRange();
            specs.push_back({withId->paramID, range.start, range.end,
                             withId->convertFrom0to1(withId->getDefaultValue())});
        }
    synthcat::state::canonicaliseParameters(parsed->parameters,specs);
    {
        synthcat::dsp::EQHostModule::StateRestoreScope restoring(eqModule);
        apvts.replaceState (parsed->parameters);
    }

    // A missing CHAIN node (state from 0.1.0) restores the default order. Unknown, duplicate or
    // missing ids and anchor violations are repaired inside restoreOrder().
    chain.restoreOrder (parsed->hasChainOrder ? parsed->chainOrder : juce::StringArray());
    parameterHistory.invalidate();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
#if defined(SYNTHCAT_EXPERIMENTAL_EQ) && SYNTHCAT_EXPERIMENTAL_EQ
    constexpr bool useEQ = true;
#else
    constexpr bool useEQ = false;
#endif
#if defined(SYNTHCAT_EXPERIMENTAL_EQ_FIXED) && SYNTHCAT_EXPERIMENTAL_EQ_FIXED
    constexpr bool fixedEQ = true;
#else
    constexpr bool fixedEQ = false;
#endif
#if defined(SYNTHCAT_EXPERIMENTAL_EQ_AUTO) && SYNTHCAT_EXPERIMENTAL_EQ_AUTO
    constexpr bool autoEQ = true;
#else
    constexpr bool autoEQ = false;
#endif
    constexpr int presetBudget = autoEQ ? synthcat::eq::factoryPresetBudgetChoice : 0;
#if SYNTHCAT_EXPERIMENTAL_MULTIBAND_MODE == 1
    return new SynthCatProcessor(SynthCatProcessor::ExperimentalMultiband::minimumPhase, useEQ, fixedEQ, autoEQ, presetBudget);
#elif SYNTHCAT_EXPERIMENTAL_MULTIBAND_MODE == 2
    return new SynthCatProcessor(SynthCatProcessor::ExperimentalMultiband::linearPhase, useEQ, fixedEQ, autoEQ, presetBudget);
#elif SYNTHCAT_EXPERIMENTAL_MULTIBAND_MODE == 3
    return new SynthCatProcessor(SynthCatProcessor::ExperimentalMultiband::selectable, useEQ, fixedEQ, autoEQ, presetBudget);
#else
    return new SynthCatProcessor(SynthCatProcessor::ExperimentalMultiband::disabled, useEQ, fixedEQ, autoEQ, presetBudget);
#endif
}
