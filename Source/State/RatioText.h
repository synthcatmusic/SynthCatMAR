#pragma once
#include <juce_core/juce_core.h>

namespace synthcat::params
{
    // Presentation only; callers retain the original normalisable range and IDs.
    inline juce::String compressorRatioText(float value, int maxLength)
    {
        auto number = juce::String(value, 2).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
        auto full = number + ":1";
        if (maxLength <= 0 || full.length() <= maxLength) return full;
        // A short host buffer may not fit the complete notation. Never emit a dangling colon.
        return number.substring(0, maxLength).trimCharactersAtEnd(".");
    }
    inline float compressorRatioValue(const juce::String& text)
    {
        return text.upToFirstOccurrenceOf(":", false, false).trim().getFloatValue();
    }
}
