#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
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
        void setStereoVisible (bool visible);

    private:
        void timerCallback() override;
        void drawScope (juce::Graphics&, juce::Rectangle<float>, bool live, bool pre);
        SynthCatProcessor& processor;
        std::unique_ptr<synthcat::dsp::AnalysisFrame> frameStorage = std::make_unique<synthcat::dsp::AnalysisFrame>();
        synthcat::dsp::AnalysisFrame& frame = *frameStorage;
        double lastFrameMs = 0.0;
        juce::TextButton source { "POST" }, smooth { "SMOOTH" }, hold { "PEAK HOLD" }, reset { "RESET PEAK" };
        juce::TextButton scopeButton { "STEREO" };
        juce::ComboBox fftSize, octave;
        synthcat::dsp::OctaveSmoother octaveSmoother;
    };
}
