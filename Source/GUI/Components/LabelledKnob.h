#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "HostParameterControl.h"

namespace synthcat::gui
{
    /** Rotary slider + title + value read-out, bound to an APVTS parameter. */
    class LabelledKnob final : public juce::Component
    {
    public:
        LabelledKnob (juce::AudioProcessorValueTreeState& state, const juce::String& parameterID,
                      const juce::String& title, const juce::String& tooltip);

        void resized() override;

    private:
        HostSlider slider;
        juce::Label  titleLabel;
        juce::AudioProcessorValueTreeState::SliderAttachment attachment;
    };
}
