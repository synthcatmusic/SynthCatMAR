#pragma once

#include <juce_graphics/juce_graphics.h>

namespace synthcat::theme
{
    // Dark charcoal base, cyan / electric-blue accents, orange / red for overloads.
    inline const juce::Colour background   { 0xff14171b };
    inline const juce::Colour backgroundHi { 0xff1b1f25 };
    inline const juce::Colour panel        { 0xff1f242b };
    inline const juce::Colour panelEdge    { 0xff2e353e };
    inline const juce::Colour track        { 0xff2a3038 };
    inline const juce::Colour text         { 0xffeaf0f4 };
    inline const juce::Colour textDim      { 0xff8794a0 };
    inline const juce::Colour cyan         { 0xff19d3f5 };
    inline const juce::Colour electricBlue { 0xff2f7bff };
    inline const juce::Colour warning      { 0xffff9a1f };   // orange: approaching 0 dBFS / bypassed
    inline const juce::Colour overload     { 0xffff3b30 };   // red: clipping
}
