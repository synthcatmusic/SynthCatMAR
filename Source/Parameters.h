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

    /** Naming scheme for parameters added by later phases (never rename, never reuse):
          module parameter   <module_id>_<name>      e.g. "limiter_ceiling"
          module bypass      <module_id>_bypass      (automatable bool, >= 0.5 = bypassed)
        The module processing ORDER is not an automatable parameter; it is stored in the CHAIN node of
        the plugin state (see State/PluginState.h). The state format version lives there too. */
    inline constexpr int   kParameterVersion = 1;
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
