#pragma once

#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>

namespace synthcat::test
{
    constexpr double kPi = 3.14159265358979323846;

    inline juce::AudioBuffer<float> sine (int channels, int numSamples, double sr, double freq, float amp)
    {
        juce::AudioBuffer<float> b (channels, numSamples);
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                b.setSample (ch, i, amp * (float) std::sin (2.0 * kPi * freq * (double) i / sr));
        return b;
    }

    inline juce::AudioBuffer<float> dc (int channels, int numSamples, float value)
    {
        juce::AudioBuffer<float> b (channels, numSamples);
        for (int ch = 0; ch < channels; ++ch)
            juce::FloatVectorOperations::fill (b.getWritePointer (ch), value, numSamples);
        return b;
    }

    inline juce::AudioBuffer<float> impulse (int channels, int numSamples, int index, float value = 1.0f)
    {
        juce::AudioBuffer<float> b (channels, numSamples);
        b.clear();
        for (int ch = 0; ch < channels; ++ch)
            b.setSample (ch, index, value);
        return b;
    }

    inline float maxAbsDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from = 0)
    {
        float m = 0.0f;
        for (int ch = 0; ch < a.getNumChannels(); ++ch)
            for (int i = from; i < a.getNumSamples(); ++i)
                m = juce::jmax (m, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        return m;
    }

    inline float maxStep (const juce::AudioBuffer<float>& b, int ch, int from = 1)
    {
        float m = 0.0f;
        for (int i = juce::jmax (1, from); i < b.getNumSamples(); ++i)
            m = juce::jmax (m, std::abs (b.getSample (ch, i) - b.getSample (ch, i - 1)));
        return m;
    }

    inline float minValue (const juce::AudioBuffer<float>& b, int ch)
    {
        float m = b.getSample (ch, 0);
        for (int i = 1; i < b.getNumSamples(); ++i) m = juce::jmin (m, b.getSample (ch, i));
        return m;
    }

    inline float maxValue (const juce::AudioBuffer<float>& b, int ch)
    {
        float m = b.getSample (ch, 0);
        for (int i = 1; i < b.getNumSamples(); ++i) m = juce::jmax (m, b.getSample (ch, i));
        return m;
    }

    inline bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i)))
                    return false;
        return true;
    }

    /** Index of the largest |sample| in a channel. */
    inline int peakIndex (const juce::AudioBuffer<float>& b, int ch)
    {
        int idx = 0; float best = -1.0f;
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (std::abs (b.getSample (ch, i)) > best) { best = std::abs (b.getSample (ch, i)); idx = i; }
        return idx;
    }

    /** Largest |sample| outside [keepFrom, keepTo] (used to prove an impulse produced nothing else). */
    inline float maxAbsOutside (const juce::AudioBuffer<float>& b, int ch, int keepFrom, int keepTo)
    {
        float m = 0.0f;
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (i < keepFrom || i > keepTo)
                m = juce::jmax (m, std::abs (b.getSample (ch, i)));
        return m;
    }
}
