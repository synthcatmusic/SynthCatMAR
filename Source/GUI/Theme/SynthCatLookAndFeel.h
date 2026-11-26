#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace synthcat::gui
{
    class SynthCatLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        SynthCatLookAndFeel();

        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                               float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                               juce::Slider&) override;

        void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

        juce::Font getLabelFont (juce::Label&) override;
    };
}
