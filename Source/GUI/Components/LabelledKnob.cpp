#include "LabelledKnob.h"

namespace synthcat::gui
{
    LabelledKnob::LabelledKnob (juce::AudioProcessorValueTreeState& state, const juce::String& parameterID,
                                const juce::String& title, const juce::String& tooltip)
        : attachment (state, parameterID, slider)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        setComponentID (parameterID + "_knob");
        slider.setComponentID (parameterID);
        if (const auto* p = state.getParameter (parameterID))
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.setTooltip (tooltip);
        addAndMakeVisible (slider);

        titleLabel.setText (title, juce::dontSendNotification);
        titleLabel.setJustificationType (juce::Justification::centred);
        titleLabel.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
        titleLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (titleLabel);
    }

    void LabelledKnob::resized()
    {
        auto area = getLocalBounds();
        titleLabel.setBounds (area.removeFromTop (20));
        slider.setBounds (area);
    }
}
