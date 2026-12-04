#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Components/HostParameterControl.h"
#include "LimiterHistoryPlot.h"
#include "../../DSP/Metering/MeteringEngine.h"
#include <array>
#include <memory>

class SynthCatProcessor;

namespace synthcat::gui
{
    // All UI and history reads are on the message thread. No DSP is run here.
    class LimiterPanel final : public juce::Component, private juce::Timer
    {
    public:
        explicit LimiterPanel(SynthCatProcessor&);
        ~LimiterPanel() override { stopTimer(); }
        void visibilityChanged() override;
        void resized() override;
        void paint(juce::Graphics&) override;
        void refreshNow();
        int refreshIntervalMs() const noexcept {return isTimerRunning()?getTimerInterval():0;}
        void setHistoryFrozen(bool);
        bool isHistoryFrozen() const noexcept {return historyFrozen;}
        std::uint64_t displayedHistoryEnd() const noexcept {return isHistoryFrozen()?frozen->end:live->end;}
        unsigned displayedColumns() const noexcept {return plot.count;}
    private:
        using State=juce::AudioProcessorValueTreeState;
        static constexpr std::size_t count=6;
        SynthCatProcessor& processor;
        juce::Label title,status,note,grLabel,peakLabel,historyStatus;
        juce::ComboBox timeScale,presetSelector;
        juce::Label presetLabel;
        void applyPreset(int);
        void refreshPreset(bool force=false);
        int lastReflectedPreset=0;
        juce::ToggleButton freeze{"FREEZE"};
        HostToggleButton bypass{"BYPASS"};
        std::array<HostSlider,count> knobs;
        std::array<juce::Label,count> labels;
        std::unique_ptr<State::ButtonAttachment> bypassAttachment;
        std::array<std::unique_ptr<State::SliderAttachment>,count> attachments;
        std::unique_ptr<synthcat::dsp::LimiterHistory::Snapshot> scratch =
            std::make_unique<synthcat::dsp::LimiterHistory::Snapshot>();
        using Snapshot=synthcat::dsp::LimiterHistory::Snapshot;
        std::unique_ptr<Snapshot> live=std::make_unique<Snapshot>(),frozen=std::make_unique<Snapshot>();
        LimiterHistoryPlot plot;
        synthcat::dsp::MeterSnapshot meter;
        unsigned windowSeconds=3;
        std::uint64_t lastEnd=0;
        double lastUpdateMs=0.;
        bool sawAdvance=false,grValid=false,historyFrozen=false;
        float reductionDb=0.f;
        juce::Rectangle<int> grArea,plotArea;
        void updatePlot();
        void drawHistory(juce::Graphics&);
        void timerCallback() override {refreshNow();}
    };
}
