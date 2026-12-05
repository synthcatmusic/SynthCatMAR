#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "State/RatioText.h"
#include "DSP/EQ/EQHostParameters.h"
#include "DSP/Dynamics/CompressorStyle.h"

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

        // Phase 7: append-only host parameter IDs.
        inline constexpr const char* compressorBypass = "compressor_bypass";
        inline constexpr const char* compressorThreshold = "compressor_threshold";
        inline constexpr const char* compressorRatio = "compressor_ratio";
        inline constexpr const char* compressorKnee = "compressor_knee";
        inline constexpr const char* compressorAttack = "compressor_attack";
        inline constexpr const char* compressorRelease = "compressor_release";
        inline constexpr const char* compressorMakeup = "compressor_makeup";
        inline constexpr const char* compressorMix = "compressor_mix";
        inline constexpr const char* compressorStereoLink = "compressor_stereo_link";
        inline constexpr const char* compressorDetector = "compressor_detector";
        inline constexpr const char* compressorDetectorSource = "compressor_detector_source";
        inline constexpr const char* compressorScHpEnabled = "compressor_sc_hp_enabled";
        inline constexpr const char* compressorScLpEnabled = "compressor_sc_lp_enabled";
        inline constexpr const char* compressorScHpHz = "compressor_sc_hp_hz";
        inline constexpr const char* compressorScLpHz = "compressor_sc_lp_hz";
        inline constexpr const char* compressorAutoRelease = "compressor_auto_release";
        inline constexpr const char* compressorLookahead = "compressor_lookahead_ms";
        inline constexpr const char* compressorStyle = "compressor_style";
        inline constexpr const char* transientBypass = "transient_shaper_bypass";
        inline constexpr const char* transientAttack = "transient_shaper_attack";
        inline constexpr const char* transientSustain = "transient_shaper_sustain";
        inline constexpr const char* transientMix = "transient_shaper_mix";
        // Phase 7.3 experimental IDs. Never reuse these names.
        inline constexpr std::array<const char*,3> multibandDetectorSource{{"multiband_low_detector_source","multiband_mid_detector_source","multiband_high_detector_source"}};
        inline constexpr const char* multibandLatencyPolicy = "multiband_latency_policy";
        inline constexpr const char* multibandPhase = "multiband_phase_mode";
        inline constexpr const char* multibandBypass = "multiband_bypass";
        inline constexpr const char* multibandMix = "multiband_mix";
        inline constexpr const char* multibandLowCut = "multiband_low_cutoff";
        inline constexpr const char* multibandHighCut = "multiband_high_cutoff";
        enum BandControl { threshold, ratio, knee, attack, release, makeup, mix, stereoLink, detector, solo, mute, bandControlCount };
        inline constexpr std::array<std::array<const char*,bandControlCount>,3> multibandBand{{
            {{"multiband_low_threshold", "multiband_low_ratio", "multiband_low_knee", "multiband_low_attack", "multiband_low_release", "multiband_low_makeup", "multiband_low_mix", "multiband_low_stereo_link", "multiband_low_detector", "multiband_low_solo", "multiband_low_mute"}},
            {{"multiband_mid_threshold", "multiband_mid_ratio", "multiband_mid_knee", "multiband_mid_attack", "multiband_mid_release", "multiband_mid_makeup", "multiband_mid_mix", "multiband_mid_stereo_link", "multiband_mid_detector", "multiband_mid_solo", "multiband_mid_mute"}},
            {{"multiband_high_threshold", "multiband_high_ratio", "multiband_high_knee", "multiband_high_attack", "multiband_high_release", "multiband_high_makeup", "multiband_high_mix", "multiband_high_stereo_link", "multiband_high_detector", "multiband_high_solo", "multiband_high_mute"}}
        }};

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
    inline constexpr int kParameterVersionPhase7 = 5;
    inline constexpr int kParameterVersionPhase72 = 6;
    inline constexpr int kParameterVersionPhase73 = 7;
    inline constexpr int kParameterVersionPhase8 = 8;
    inline constexpr int kParameterVersionCompressorSC = 14; // after FineQ Auto Gain (13)
    inline constexpr int kParameterVersionCompressorAutoRelease = 15;
    inline constexpr int kParameterVersionCompressorLookahead = 16;
    inline constexpr int kParameterVersionCompressorStyle = 17;
    inline constexpr float kGainMinDb        = -24.0f;
    inline constexpr float kGainMaxDb        =  24.0f;

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout(bool multiband=false, bool adjustableCutoffs=false, bool selectablePhase=false, bool experimentalEQ=false, bool fixedEQ=false, bool automaticEQ=false, int defaultEQBudgetChoice=0)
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
            StringArray { "2x", "4x", "8x" }, 0, AudioParameterChoiceAttributes().withAutomatable (true)));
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

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { id::compressorBypass, kParameterVersionPhase7 }, "Compressor Bypass", true));
        // Text conversion only. Keep host label, ID, version, range and default intact.
        const auto compressorAttributes = [](const char* unit)
        {
            auto a = AudioParameterFloatAttributes().withLabel(unit);
            if (String(unit) != ":1") return a;
            return a.withStringFromValueFunction(compressorRatioText)
                    .withValueFromStringFunction(compressorRatioValue);
        };
        const auto addComp = [&](const char* paramId, const char* name, float lo, float hi, float step, float def, const char* unit)
        {
            layout.add (std::make_unique<AudioParameterFloat> (
                ParameterID { paramId, kParameterVersionPhase7 }, name,
                NormalisableRange<float> (lo, hi, step), def,
                compressorAttributes(unit)));
        };
        addComp (id::compressorThreshold, "Compressor Threshold", -80.0f, 0.0f, 0.1f, -18.0f, "dBFS");
        addComp (id::compressorRatio, "Compressor Ratio", 1.0f, 40.0f, 0.01f, 2.0f, ":1");
        addComp (id::compressorKnee, "Compressor Knee", 0.0f, 24.0f, 0.1f, 6.0f, "dB");
        addComp (id::compressorAttack, "Compressor Attack", 0.01f, 1000.0f, 0.01f, 10.0f, "ms");
        addComp (id::compressorRelease, "Compressor Release", 1.0f, 5000.0f, 1.0f, 100.0f, "ms");
        addComp (id::compressorMakeup, "Compressor Makeup Gain", -24.0f, 24.0f, 0.1f, 0.0f, "dB");
        addComp (id::compressorMix, "Compressor Mix", 0.0f, 100.0f, 0.1f, 100.0f, "%");
        addComp (id::compressorStereoLink, "Compressor Stereo Link", 0.0f, 100.0f, 0.1f, 100.0f, "%");
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { id::compressorDetector, kParameterVersionPhase7 }, "Compressor Detector",
            StringArray { "Peak", "RMS" }, 0));

        layout.add (std::make_unique<AudioParameterBool> (
            ParameterID { id::transientBypass, kParameterVersionPhase72 }, "Transient Shaper Bypass", true));
        const auto addTransient = [&](const char* paramId, const char* name, float lo, float hi, float def, const char* unit)
        {
            layout.add (std::make_unique<AudioParameterFloat> (
                ParameterID { paramId, kParameterVersionPhase72 }, name,
                NormalisableRange<float> (lo, hi, .1f), def,
                AudioParameterFloatAttributes().withLabel (unit)));
        };
        addTransient (id::transientAttack, "Transient Shaper Attack", -12, 12, 0, "dB");
        addTransient (id::transientSustain, "Transient Shaper Sustain", -12, 12, 0, "dB");
        addTransient (id::transientMix, "Transient Shaper Mix", 0, 100, 100, "%");
        // OFF retains the published layout. Both experimental modes share band IDs;
        // cutoff automation is exposed only for IIR until a FIR producer is integrated.
        if (multiband)
        {
            constexpr int version = kParameterVersionPhase73;
            const auto add = [&](const char* paramId, String name, float lo, float hi, float step, float def, const char* unit)
            {
                layout.add (std::make_unique<AudioParameterFloat> (ParameterID { paramId, version }, name,
                    NormalisableRange<float> (lo, hi, step), def, compressorAttributes(unit)));
            };
            const auto flag = [&](const char* paramId, String name, bool def)
            {
                layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramId, version }, name, def));
            };
            flag(id::multibandBypass, "Multiband Bypass", true);
            add(id::multibandMix, "Multiband Mix", 0, 100, .1f, 100, "%");
            const char* names[]{"Low", "Mid", "High"};
            for (std::size_t k=0; k<id::multibandBand.size(); ++k)
            {
                const auto& b=id::multibandBand[k];
                const String prefix=String("Multiband ")+names[k]+" ";
                add(b[id::threshold],prefix+"Threshold",-80,0,.1f,-18,"dBFS");
                add(b[id::ratio],prefix+"Ratio",1,40,.01f,2,":1");
                add(b[id::knee],prefix+"Knee",0,24,.1f,6,"dB");
                add(b[id::attack],prefix+"Attack",.01f,1000,.01f,10,"ms");
                add(b[id::release],prefix+"Release",1,5000,1,100,"ms");
                add(b[id::makeup],prefix+"Makeup",-24,24,.1f,0,"dB");
                add(b[id::mix],prefix+"Mix",0,100,.1f,100,"%");
                add(b[id::stereoLink],prefix+"Stereo Link",0,100,.1f,100,"%");
                layout.add(std::make_unique<AudioParameterChoice>(ParameterID{b[id::detector],version},prefix+"Detector",StringArray{"Peak","RMS"},0));
                flag(b[id::solo],prefix+"Solo",false);
                flag(b[id::mute],prefix+"Mute",false);
            }
            if (adjustableCutoffs || selectablePhase)
            {
                add(id::multibandLowCut,"Multiband Low Crossover",150,800,1,180,"Hz");
                add(id::multibandHighCut,"Multiband High Crossover",1500,8000,1,2500,"Hz");
            }
            if (selectablePhase)
            {
                layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::multibandPhase,version},
                    "Multiband Phase Mode",StringArray{"Minimum Phase","Linear Phase"},0,
                    AudioParameterChoiceAttributes().withAutomatable(true)));
                layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::multibandLatencyPolicy,version},
                    "Multiband Latency Policy (on prepare)",StringArray{"Minimum Latency","Live Switch (experimental)"},0,
                    AudioParameterChoiceAttributes().withAutomatable(false)));
            }
        }
        // Append after every existing factory-mode parameter; preserve prior IDs and indices.
        layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::compressorDetectorSource,kParameterVersionPhase8},
            "Compressor Detector Source",StringArray{"Internal","Pre","External"},0));
        if(multiband){
            const StringArray names{"Multiband Low Detector Source","Multiband Mid Detector Source","Multiband High Detector Source"};
            for(std::size_t k=0;k<id::multibandDetectorSource.size();++k)
                layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::multibandDetectorSource[k],kParameterVersionPhase8},names[static_cast<int>(k)],StringArray{"Internal","Pre","External"},0));
        }
        if (experimentalEQ || fixedEQ || automaticEQ) synthcat::eq::appendHostParameters(layout, fixedEQ, automaticEQ, defaultEQBudgetChoice);
        // Append after EQ too: preserve every pre-existing parameter index.
        layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::compressorScHpEnabled,kParameterVersionCompressorSC},"Compressor Sidechain HP",false));
        layout.add(std::make_unique<AudioParameterFloat>(ParameterID{id::compressorScHpHz,kParameterVersionCompressorSC},
            "Compressor Sidechain HP Frequency",NormalisableRange<float>(10.f,20000.f,1.f),80.f,AudioParameterFloatAttributes().withLabel("Hz")));
        layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::compressorScLpEnabled,kParameterVersionCompressorSC},"Compressor Sidechain LP",false));
        layout.add(std::make_unique<AudioParameterFloat>(ParameterID{id::compressorScLpHz,kParameterVersionCompressorSC},
            "Compressor Sidechain LP Frequency",NormalisableRange<float>(10.f,20000.f,1.f),12000.f,AudioParameterFloatAttributes().withLabel("Hz")));
        layout.add(std::make_unique<AudioParameterBool>(ParameterID{id::compressorAutoRelease,kParameterVersionCompressorAutoRelease},"Compressor Auto Release",false));
        layout.add(std::make_unique<AudioParameterFloat>(ParameterID{id::compressorLookahead,kParameterVersionCompressorLookahead},
            "Compressor Lookahead (on prepare)",NormalisableRange<float>(0.f,20.f,.1f),0.f,
            AudioParameterFloatAttributes().withLabel("ms").withAutomatable(false)));
        StringArray compressorStyles;
        for(const auto* name:synthcat::dynamics::compressorStyleNames)compressorStyles.add(name);
        layout.add(std::make_unique<AudioParameterChoice>(ParameterID{id::compressorStyle,kParameterVersionCompressorStyle},
            "Compressor Style",compressorStyles,0,AudioParameterChoiceAttributes().withAutomatable(true)));
        return layout;
    }
}
