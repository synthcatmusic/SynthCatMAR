#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace synthcat::params
{
    /** Parameter IDs are part of the saved-state / automation contract.
        Never rename an existing ID; add new ones and bump kParameterVersion. */
    namespace id
    {
        inline constexpr const char* globalBypass = "global_bypass";
        inline constexpr const char* inputGain    = "input_gain";
        inline constexpr const char* outputGain   = "output_gain";
    }

    inline constexpr int   kParameterVersion = 1;
    inline constexpr int   kStateVersion     = 1;
    inline constexpr float kGainMinDb        = -24.0f;
    inline constexpr float kGainMaxDb        =  24.0f;

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { id::globalBypass, kParameterVersion }, "Global Bypass", false));

        const auto dbAttributes = AudioParameterFloatAttributes().withLabel ("dB");

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::inputGain, kParameterVersion }, "Input Gain",
            NormalisableRange<float> (kGainMinDb, kGainMaxDb, 0.1f), 0.0f, dbAttributes));

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::outputGain, kParameterVersion }, "Output Gain",
            NormalisableRange<float> (kGainMinDb, kGainMaxDb, 0.1f), 0.0f, dbAttributes));

        return layout;
    }
}
