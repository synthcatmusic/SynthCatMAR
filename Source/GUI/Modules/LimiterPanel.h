#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../../DSP/Limiter/LimiterHistory.h"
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
    private:
        using State=juce::AudioProcessorValueTreeState;
        static constexpr std::size_t count=6;
        SynthCatProcessor& processor;
        juce::Label title,status,note,grLabel,peakLabel;
        juce::ToggleButton bypass{"BYPASS"};
        std::array<juce::Slider,count> knobs;
        std::array<juce::Label,count> labels;
        std::unique_ptr<State::ButtonAttachment> bypassAttachment;
        std::array<std::unique_ptr<State::SliderAttachment>,count> attachments;
        std::unique_ptr<synthcat::dsp::LimiterHistory::Snapshot> scratch =
            std::make_unique<synthcat::dsp::LimiterHistory::Snapshot>();
        std::uint64_t lastEnd=0;
        double lastUpdateMs=0.;
        bool sawAdvance=false,grValid=false;
        float reductionDb=0.f;
        juce::Rectangle<int> grArea;
        void timerCallback() override {refreshNow();}
    };
}
