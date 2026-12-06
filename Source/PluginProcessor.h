#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <algorithm>
#include <cstdint>

#include "DSP/Analysis/AnalysisWorker.h"
#include "DSP/EQ/EQAutoGain.h"
#include "DSP/Analysis/MonitorMatrix.h"
#include "DSP/Analysis/BandAudition.h"
#include "DSP/Chain/ModuleChain.h"
#include "DSP/LockFree.h"
#include "DSP/Limiter/LimiterHistory.h"
#include "DSP/Dynamics/CompressorTelemetry.h"
#include "DSP/Dynamics/CompressorDetectorTelemetry.h"
#include "DSP/Dynamics/CompressorHistory.h"
#include "DSP/Dynamics/CompressorLookaheadStatus.h"
#include "DSP/Dynamics/TransientShaperTelemetry.h"
#include "DSP/Dynamics/TransientShaperHistory.h"
#include "DSP/Dynamics/ThreeBandHistory.h"

namespace synthcat::dsp { class LimiterModule; class CompressorModule; class TransientShaperModule; class ThreeBandModule; class EQHostModule; }
#include "DSP/Metering/MeteringEngine.h"
#include "Parameters.h"
namespace synthcat::eq { struct EQDisplaySnapshot; struct EQProgrammeFrame; struct EQPresetState; }
#include "State/AnalysisPreferences.h"
#include "State/ParameterEditHistory.h"
namespace synthcat::gui::fineq { struct MatchRequest; struct MatchProposal; }

class SynthCatProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int kMaxChannels = synthcat::dsp::ModuleChain::kMaxChannels;

    enum class ExperimentalMultiband { disabled, minimumPhase, linearPhase, selectable };
    explicit SynthCatProcessor(ExperimentalMultiband multiband = ExperimentalMultiband::disabled, bool experimentalEQ = false, bool fixedEQ = false, bool automaticEQ = false, int defaultEQBudgetChoice = 0);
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
    // Conservative finite reporting horizon for the active 2 Hz IIR tail.
    double getTailLengthSeconds() const override { return 6.0; }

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
    synthcat::state::ParameterEditHistory parameterHistory;
    bool replayParameterEdit(bool redo);

    /** Sample-peak mailboxes read by the GUI (lock-free). */
    synthcat::dsp::AtomicPeak inputPeak, outputPeak;

    /** The module chain. Modules must be added before prepareToPlay(); the plugin registers its own
        in the constructor, tests may add probe modules. */
    synthcat::dsp::ModuleChain& getChain() noexcept { return chain; }
    const std::atomic<unsigned>& getActiveSaturationFactor() const noexcept { return activeSaturationFactor; }

    /** Loudness / peak / clipping analysis of the OUTPUT signal (after the chain and the global bypass).
        Read-only; measures the master before temporary audition and never modifies audio. */
    synthcat::dsp::MeteringEngine& getMetering() noexcept { return metering; }

    /** Latest analysis frame: single message-thread reader only. */
    bool readAnalysisSnapshot (synthcat::dsp::AnalysisFrame& frame) noexcept { return analysis->readSnapshot (frame); }
    bool requestAnalysisConfiguration (std::uint32_t size, bool smooth, synthcat::dsp::AnalysisWindow window = synthcat::dsp::AnalysisWindow::Hann) noexcept { return analysis->requestConfiguration (size, smooth, window); }
    std::uint32_t analysisConfiguration() const noexcept { return analysis->configuration(); }
    void resetAnalysisPeaks() noexcept { analysis->requestPeakReset(); }
    std::uint64_t analysisDroppedSamples() const noexcept { return analysis->droppedSamples(); }
    // Session-local opt-in, not saved in APVTS or exposed as automation.
    // The manager UI and project/group isolation are a later increment.
    void requestInstanceSharing(bool enabled) noexcept {analysis->requestInstanceSharing(enabled);}
    bool instanceSharingRequested() const noexcept {return analysis->instanceSharingRequested();}
    synthcat::dsp::InstanceSpectrumRegistry::Id instanceIdentity() const noexcept {return analysis->instanceIdentity();}
    synthcat::dsp::InstanceSpectrumRegistry::Snapshot readInstancePeers(){return analysis->readInstancePeers();}
    bool requestInstanceGroup(unsigned group) noexcept {return analysis->requestInstanceGroup(group);}
    unsigned requestedInstanceGroup() const noexcept {return analysis->requestedInstanceGroup();}
    synthcat::dsp::InstanceSpectrumRegistry::GroupView readInstanceGroup(){return analysis->readInstanceGroup();}
    // Transient EQ Match capture, message-thread command and snapshot reader.
    using MatchCapture = synthcat::dsp::AnalysisWorker::MatchCapture;
    std::uint64_t requestMatchCapture(MatchCapture::Slot slot, MatchCapture::Input input, unsigned seconds) noexcept
    { return analysis->requestMatchCapture(slot,input,seconds); }
    void cancelMatchCapture() noexcept { analysis->cancelMatchCapture(); }
    std::uint64_t matchCaptureCommand() const noexcept { return analysis->matchCaptureCommand(); }
    bool readMatchCapture(MatchCapture::Snapshot& snapshot) noexcept { return analysis->readMatchCapture(snapshot); }
    // Message thread only. Snapshot -> worker request -> explicit transaction.
    juce::Result prepareMatchRequest(double strength,std::size_t maxBands,synthcat::gui::fineq::MatchRequest&);
    juce::Result applyMatchProposal(const synthcat::gui::fineq::MatchProposal&);
    // Message-thread measurement commands; applied gain is an automatable parameter.
    std::uint64_t requestEQAutoGain() noexcept;
    void cancelEQAutoGain() noexcept;
    std::uint64_t eqAutoGainCommand() const noexcept;
    bool readEQAutoGain(synthcat::eq::EQAutoGain::Result&) noexcept;
    bool setEQAutoGainDb(float);
    bool applyMeasuredEQAutoGain(std::uint64_t token);
    float getEQAutoGainDb() const noexcept;
    synthcat::state::DisplayPreferences getDisplayPreferences() const noexcept
    { return synthcat::state::DisplayPreferences::unpack (displayPreferences.load (std::memory_order_acquire)); }
    void setDisplayPreferences (synthcat::state::DisplayPreferences p) noexcept
    { displayPreferences.store (p.pack(), std::memory_order_release); }
    // Editor navigation is per live processor instance, not a DSP parameter or project-state field.
    struct EditorNavigation { bool processing=false; unsigned module=0; };
    EditorNavigation getEditorNavigation() const noexcept
    { const auto bits=editorNavigation.load(std::memory_order_acquire);return {(bits&1u)!=0u,bits>>1}; }
    void setEditorNavigation(EditorNavigation view) noexcept
    { editorNavigation.store((std::min(view.module,5u)<<1)|(view.processing?1u:0u),std::memory_order_release); }
    // Logical editor dimensions are per live instance, just like navigation.
    // Pack both coordinates atomically; neither APVTS nor DSP state is changed.
    static constexpr int editorMinWidth=880, editorMinHeight=560;
    static constexpr int editorMaxWidth=1800, editorMaxHeight=1100;
    static constexpr int editorDefaultWidth=1000, editorDefaultHeight=580;
    struct EditorSize { int width=editorDefaultWidth, height=editorDefaultHeight; };
    EditorSize getEditorSize() const noexcept
    {
        const auto bits=editorSize.load(std::memory_order_relaxed);
        return {static_cast<int>(bits>>16),static_cast<int>(bits&0xffffu)};
    }
    void setEditorSize(EditorSize size) noexcept
    {
        const auto w=static_cast<std::uint32_t>(std::clamp(size.width,editorMinWidth,editorMaxWidth));
        const auto h=static_cast<std::uint32_t>(std::clamp(size.height,editorMinHeight,editorMaxHeight));
        editorSize.store((w<<16)|h,std::memory_order_relaxed);
    }
    bool getAnalysisVisible() const noexcept { return analysisVisible.load (std::memory_order_acquire); }
    void setAnalysisVisible (bool visible) noexcept { analysisVisible.store (visible, std::memory_order_release); }
    synthcat::state::AnalysisSettings getAnalysisSettings() const noexcept;
    void setAnalysisSettings (synthcat::state::AnalysisSettings settings) noexcept;

    // Aligned actual master peaks (pre-monitor), with wet-only GR and flags.
    bool readLimiterHistory (synthcat::dsp::LimiterHistory::Snapshot&, bool reusePrevious=false) const noexcept;
    unsigned limiterOutputStatus() const noexcept;
    // Opt-in reuse requires an unmodified snapshot from this processor.
    bool readCompressorHistory(synthcat::dynamics::CompressorHistory::Snapshot&, bool reusePrevious = false) const noexcept;
    synthcat::dynamics::CompressorLookaheadStatus compressorLookaheadStatus() const noexcept;
    bool readTransientHistory(synthcat::dynamics::TransientShaperHistory::Snapshot&,bool reusePrevious=false) const noexcept;
    bool readTransientTelemetry(synthcat::dynamics::TransientShaperTelemetry::Snapshot&) const noexcept;
    bool readCompressorTelemetry(synthcat::dynamics::CompressorTelemetry::Snapshot&) const noexcept;
    bool readCompressorDetectorTelemetry(synthcat::dynamics::CompressorDetectorTelemetry::Snapshot&) const noexcept;

    // Phase: -2: module unavailable after preparation; -1: not prepared/absent;
    // 0: Minimum Phase; 1: Linear Phase; 2: transitioning. Policy: -1 inactive, 0 minimum, 1 live.
    // -1 absent; 0 stopped, 1 accepted/ready, 2 rejected, 3 unavailable, 4 needs prepare, 5 busy.
    // Message-thread-only EQ preset loading; the rest of the chain is untouched.
    juce::Result applyEQPreset(const synthcat::eq::EQPresetState&,const synthcat::eq::EQPresetState* expected=nullptr,
                               std::vector<juce::RangedAudioParameter*>* ongoingGestures=nullptr);
    bool readEQDisplay(synthcat::eq::EQDisplaySnapshot&) noexcept;
    void selectEQSpectralDetail(unsigned slot) noexcept;
    bool readEQProgramme(synthcat::eq::EQProgrammeFrame&) noexcept;
    void setEQProgrammeEnabled(bool enabled) noexcept;
    std::uint64_t eqProgrammeToken() const noexcept;
    std::uint64_t eqProgrammeEpoch() const noexcept;
    bool eqStreamActive() const noexcept { return processingStreamActive.load(std::memory_order_acquire); }
    int eqControlStatus() const noexcept;
    unsigned eqAppliedRevision() const noexcept; // automatic: active structural bank only
    unsigned eqAcceptedRevision() const noexcept;
    unsigned eqRequestedBankRevision() const noexcept;
    int activeMultibandPhase() const noexcept;
    int activeMultibandLatencyPolicy() const noexcept;
    struct LatencyDisplay { int samples; double milliseconds; };
    LatencyDisplay getLatencyDisplay() const noexcept
    {
        const auto v=latencyDisplay.load(std::memory_order_acquire);
        return {static_cast<int>(v & 0xffffffffu),static_cast<double>(v >> 32)/100.};
    }
    bool readMultibandHistory(synthcat::dynamics::ThreeBandHistory::Snapshot&,bool reusePrevious=false) const noexcept;
    bool readMultibandTelemetry(synthcat::dynamics::ThreeBandHistory::Latest&) const noexcept;

    // Temporary audition, deliberately not a parameter or part of saved state.
    using MonitorMode = synthcat::dsp::MonitorMode;
    void setMonitorMode (MonitorMode mode) noexcept
    {
        if (!synthcat::dsp::validMonitorMode (mode)) mode = MonitorMode::Stereo;
        if(mode!=MonitorMode::Stereo)stopBandSolo();
        monitorRequested.store (mode, std::memory_order_release);
    }
    // Transient post-master listening; never part of parameters or project state.
    bool startBandSolo(unsigned slot) noexcept;
    void stopBandSolo() noexcept {soloRequested.store(soloNone,std::memory_order_release);}
    bool bandSoloRequested() const noexcept {return soloRequested.load(std::memory_order_acquire)!=soloNone;}
    bool bandSoloActive() const noexcept {return soloActive.load(std::memory_order_acquire);}
    MonitorMode getMonitorMode() const noexcept { return monitorRequested.load (std::memory_order_acquire); }
    bool monitorIsActive() const noexcept { return monitorActive.load (std::memory_order_acquire); }

private:
    static BusesProperties makeBuses();

    juce::AudioParameterBool*  bypassParameter = nullptr;
    std::atomic<float>*        inputGainDb  = nullptr;
    std::atomic<float>*        outputGainDb = nullptr;

    std::atomic<float>*        meterOverThreshold = nullptr;
    std::atomic<float>*        meterAutoReset     = nullptr;
    bool                       wasPlaying = false;

    // Zero means no prepared stream. Module publishes the selected DSP factor.
    std::atomic<unsigned> activeSaturationFactor { 0 };
    static_assert (std::atomic<unsigned>::is_always_lock_free, "Factor mailbox must be lock-free");
    synthcat::dsp::ModuleChain chain;
    std::atomic<unsigned> eqPreparedReserve{0}, eqPreparedBudgetChoice{0};
    synthcat::dsp::EQHostModule* eqModule = nullptr; // owned by chain
    synthcat::dsp::LimiterModule* limiterModule = nullptr; // owned by chain
    synthcat::dsp::CompressorModule* compressorModule = nullptr; // owned by chain
    synthcat::dsp::TransientShaperModule* transientModule = nullptr; // owned by chain
    synthcat::dsp::ThreeBandModule* multibandModule = nullptr; // owned by chain
    synthcat::dsp::MeteringEngine metering;
    // Large FFT workspace and triple-buffer storage live on the heap, not the host/test stack.
    // Ownership is established once in construction and never changes during processing.
    std::unique_ptr<synthcat::dsp::AnalysisWorker> analysis = std::make_unique<synthcat::dsp::AnalysisWorker>();
    std::atomic<std::uint32_t> displayPreferences { synthcat::state::DisplayPreferences{}.pack() };
    std::atomic<bool> analysisVisible { false };
    std::atomic<unsigned> editorNavigation{0};
    std::atomic<std::uint32_t> editorSize{(std::uint32_t(editorDefaultWidth)<<16)|std::uint32_t(editorDefaultHeight)};
    synthcat::dsp::MonitorMatrix monitor;
    synthcat::dsp::BandAudition bandAudition;
    static constexpr unsigned soloNone=24;
    struct SoloBand {std::atomic<float>* enabled=nullptr,*hz=nullptr,*q=nullptr,*shape=nullptr;};
    std::array<SoloBand,soloNone> soloBands{};
    std::atomic<float>* soloEQBypass=nullptr;
    std::atomic<unsigned> soloRequested{soloNone};
    std::atomic<bool> soloActive{false};
    std::atomic<MonitorMode> monitorRequested { MonitorMode::Stereo };
    std::atomic<bool> monitorActive { false };
    static_assert (std::atomic<MonitorMode>::is_always_lock_free && std::atomic<bool>::is_always_lock_free,
                   "Audition communication must be lock-free");
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free,"Latency display publication must be lock-free");
    std::atomic<std::uint64_t> latencyDisplay{0}; // samples + hundredths of ms, one coherent publication
    std::atomic<bool> processingStreamActive{false};
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthCatProcessor)
};
