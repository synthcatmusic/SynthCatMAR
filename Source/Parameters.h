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

        // Phase 3 (plugin 0.3.0): metering controls. They never affect the audio.
        inline constexpr const char* meterOverThreshold = "meter_over_threshold";
        inline constexpr const char* meterAutoReset     = "meter_auto_reset";

        // Phase 5: stable host parameter IDs. Bypassed by default.
        inline constexpr const char* saturationBypass = "saturation_bypass";
        inline constexpr const char* saturationModel = "saturation_model";
        inline constexpr const char* saturationFactor = "saturation_oversampling";
        inline constexpr const char* saturationDrive = "saturation_drive";
        inline constexpr const char* saturationMix = "saturation_mix";
        inline constexpr const char* saturationCharacter = "saturation_character";
        inline constexpr const char* saturationIntensity = "saturation_intensity";
        inline constexpr const char* saturationOutput = "saturation_output";
        inline constexpr const char* saturationAutoGain = "saturation_auto_gain";
        // Phase 6: stable bypass ID; remaining controls follow in a separate increment.
        inline constexpr const char* limiterBypass = "limiter_bypass";
        inline constexpr const char* limiterDrive = "limiter_drive";
        inline constexpr const char* limiterOutputTrim = "limiter_output_trim";
        inline constexpr const char* limiterCeiling = "limiter_ceiling";
        inline constexpr const char* limiterRelease = "limiter_release";
        inline constexpr const char* limiterStereoLink = "limiter_stereo_link";
        inline constexpr const char* limiterLookahead = "limiter_lookahead";
    }

    /** Naming scheme for parameters added by later phases (never rename, never reuse):
          module parameter   <module_id>_<name>      e.g. "limiter_ceiling"
          module bypass      <module_id>_bypass      (automatable bool, >= 0.5 = bypassed)
        The module processing ORDER is not an automatable parameter; it is stored in the CHAIN node of
        the plugin state (see State/PluginState.h). The state format version lives there too. */
    inline constexpr int   kParameterVersion = 1;           // parameters present since 0.1.0
    inline constexpr int   kParameterVersionPhase3 = 2;     // parameters added in 0.3.0
    inline constexpr int kParameterVersionPhase5 = 3;
    inline constexpr int kParameterVersionPhase6 = 4;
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

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::meterOverThreshold, kParameterVersionPhase3 }, "Meter Over Threshold",
            NormalisableRange<float> (-6.0f, 0.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { id::meterAutoReset, kParameterVersionPhase3 }, "Meter Auto-Reset On Play", false));

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { id::saturationBypass, kParameterVersionPhase5 }, "Saturation Bypass", true));
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { id::saturationModel, kParameterVersionPhase5 }, "Saturation Model",
            StringArray { "Tube", "Tape", "Transformer", "Clean" }, 0));
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { id::saturationFactor, kParameterVersionPhase5 }, "Saturation Oversampling",
            StringArray { "2x", "4x", "8x" }, 0, AudioParameterChoiceAttributes().withAutomatable (false)));
        const auto addSat = [&](const char* paramId, const char* name, float lo, float hi, float step, float def, bool db)
        {
            layout.add (std::make_unique<AudioParameterFloat> (
                ParameterID { paramId, kParameterVersionPhase5 }, name,
                NormalisableRange<float> (lo, hi, step), def,
                AudioParameterFloatAttributes().withLabel (db ? "dB" : "%")));
        };
        addSat (id::saturationDrive, "Saturation Drive", 0, 24, .1f, 0, true);
        addSat (id::saturationMix, "Saturation Mix", 0, 100, .1f, 100, false);
        addSat (id::saturationCharacter, "Saturation Character", -100, 100, .1f, 0, false);
        addSat (id::saturationIntensity, "Saturation Harmonic Intensity", 0, 100, .1f, 100, false);
        addSat (id::saturationOutput, "Saturation Output", -24, 12, .1f, 0, true);

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { id::saturationAutoGain, kParameterVersionPhase5 }, "Saturation Auto Gain", false));

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { id::limiterBypass, kParameterVersionPhase6 }, "Limiter Bypass", true));

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::limiterDrive, kParameterVersionPhase6 }, "Limiter Drive",
            NormalisableRange<float> (0.f, 24.f, .1f), 0.f, dbAttributes));
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::limiterOutputTrim, kParameterVersionPhase6 }, "Limiter Output Trim",
            NormalisableRange<float> (-24.f, 0.f, .1f), 0.f, dbAttributes));

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::limiterCeiling, kParameterVersionPhase6 }, "Limiter Ceiling",
            NormalisableRange<float> (-24.f, 0.f, .1f), -1.f,
            AudioParameterFloatAttributes().withLabel ("dBTP")));
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::limiterRelease, kParameterVersionPhase6 }, "Limiter Release",
            NormalisableRange<float> (5.f, 2000.f, 1.f, .35f), 150.f,
            AudioParameterFloatAttributes().withLabel ("ms")));
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::limiterStereoLink, kParameterVersionPhase6 }, "Limiter Stereo Link",
            NormalisableRange<float> (0.f, 100.f, 1.f), 100.f,
            AudioParameterFloatAttributes().withLabel ("%")));

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id::limiterLookahead, kParameterVersionPhase6 }, "Limiter Lookahead",
            NormalisableRange<float> (0.f, 20.f, .1f), 5.f,
            AudioParameterFloatAttributes().withLabel ("ms")));

        return layout;
    }
}
