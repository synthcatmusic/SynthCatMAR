#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "GUI/Components/LabelledKnob.h"
#include "GUI/Meters/PeakMeter.h"
#include "GUI/Theme/SynthCatLookAndFeel.h"
#include "PluginProcessor.h"

class SynthCatEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SynthCatEditor (SynthCatProcessor&);
    ~SynthCatEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    SynthCatProcessor& processor;

    synthcat::gui::SynthCatLookAndFeel lookAndFeel;   // must outlive the child components
    juce::Image logo;

    synthcat::gui::LabelledKnob inputKnob, outputKnob;
    synthcat::gui::PeakMeter    inputMeter, outputMeter;

    juce::ToggleButton bypassButton { "BYPASS" };
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment;

    juce::Label latencyLabel;
    juce::TooltipWindow tooltipWindow { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthCatEditor)
};
