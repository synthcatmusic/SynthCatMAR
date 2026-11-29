#pragma once

#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>

#include "../../DSP/Metering/MeteringEngine.h"
#include "../Components/LabelledKnob.h"

class SynthCatProcessor;

namespace synthcat::gui
{
    /** Loudness / peak / clipping display with its controls. It only READS the analysis engine:
        the snapshot arrives through a lock-free mailbox and the history through atomic floats. */
    class LoudnessPanel final : public juce::Component, private juce::Timer
    {
    public:
        explicit LoudnessPanel (SynthCatProcessor&);
        ~LoudnessPanel() override { stopTimer(); }

        void paint (juce::Graphics&) override;
        void resized() override;

        /** For tests / screenshots: pulls the newest data immediately. */
        void refreshNow() { timerCallback(); }

    private:
        void timerCallback() override;
        void drawReadout (juce::Graphics&, juce::Rectangle<float> area, const juce::String& title, const juce::String& value,
                          const juce::String& unit, const juce::String& detail, juce::Colour valueColour, float valueHeight) const;
        void drawHistory (juce::Graphics&, juce::Rectangle<float> area) const;

        synthcat::dsp::MeteringEngine& metering;
        synthcat::dsp::MeterSnapshot snapshot;
        std::vector<synthcat::dsp::LoudnessHistory::Point> points, historyScratch;
        int numPoints = 0;

        juce::TextButton resetButton { "RESET" };
        juce::ToggleButton autoResetButton { "AUTO-RESET ON PLAY" };
        LabelledKnob overKnob;
        juce::AudioProcessorValueTreeState::ButtonAttachment autoResetAttachment;

        juce::Rectangle<float> readoutArea, historyArea, statsArea;
    };
}
