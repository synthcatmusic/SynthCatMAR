#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "../../DSP/Analysis/AnalysisWorker.h"

class SynthCatProcessor;

namespace synthcat::gui
{
    class AnalysisPanel final : public juce::Component, private juce::Timer
    {
    public:
        explicit AnalysisPanel (SynthCatProcessor&);
        ~AnalysisPanel() override { stopTimer(); }
        void paint (juce::Graphics&) override;
        void resized() override;
        void refreshNow();
        bool hasLiveFrame() const noexcept;

    private:
        void timerCallback() override;
        SynthCatProcessor& processor;
        synthcat::dsp::AnalysisFrame frame;
        double lastFrameMs = 0.0;
        juce::TextButton source { "POST" };
    };
}
