#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include "../../DSP/Analysis/AnalysisWorker.h"
#include "../../DSP/Analysis/ScopeHistory.h"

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
        void applyStereoVisible (bool visible);
        void syncPreferences();
        void saveDisplayPreferences();
        void drawScope (juce::Graphics&, juce::Rectangle<float>, bool live, bool pre);
        SynthCatProcessor& processor;
        std::unique_ptr<synthcat::dsp::AnalysisFrame> frameStorage = std::make_unique<synthcat::dsp::AnalysisFrame>();
        synthcat::dsp::AnalysisFrame& frame = *frameStorage;
        double lastFrameMs = 0.0;
        juce::TextButton smooth { "SMOOTH" }, hold { "PEAK HOLD" }, reset { "RESET PEAK" }, trails { "TRAILS" };
        juce::TextButton scopeButton { "STEREO" };
        juce::ComboBox source, fftSize, octave, sensitivity, window;
        std::unique_ptr<synthcat::dsp::ScopeHistory> history = std::make_unique<synthcat::dsp::ScopeHistory>();
        synthcat::dsp::OctaveSmoother octaveSmoother;
    };
}
