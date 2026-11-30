#pragma once
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::dsp
{
    // Factory response presets: deliberately exclude gain staging and bypass.
    // Values are plain host units, not normalized parameters or loudness targets.
    struct LimiterPreset
    {
        const char* name;
        const char* description;
        std::array<float,4> values; // ceiling dBTP, lookahead ms, release ms, link %
    };
    inline constexpr std::array<LimiterPreset,8> limiterPresets{{
        {"Transparent", "General starting point; moderate anticipation and recovery.", {-1.f,5.f,150.f,100.f}},
        {"Punchy", "Short anticipation and fast recovery for transient-rich material.", {-1.f,2.f,50.f,100.f}},
        {"Smooth", "Longer anticipation and slower recovery.", {-1.f,10.f,300.f,100.f}},
        {"Aggressive", "Short recovery and higher requested ceiling; check distortion and encoding headroom.", {-.3f,3.f,40.f,100.f}},
        {"Streaming", "Conservative starting ceiling; no loudness or codec compliance guarantee.", {-1.f,5.f,200.f,100.f}},
        {"Wide Stereo", "Partial primary stereo linking, not a stereo widener; final guard remains linked.", {-1.f,5.f,150.f,75.f}},
        {"Broadcast", "Extra peak headroom; not a broadcast loudness compliance preset.", {-2.f,10.f,250.f,100.f}},
        {"Classical", "Long anticipation and recovery for dynamic material.", {-1.f,15.f,500.f,100.f}}
    }};
    // 0 is Custom; 1..8 are stable factory menu identifiers.
    inline constexpr const LimiterPreset* limiterPresetForId(int id) noexcept
    {
        return id>0&&static_cast<std::size_t>(id)<=limiterPresets.size()
            ? &limiterPresets[static_cast<std::size_t>(id-1)] : nullptr;
    }
    inline int matchLimiterPreset(const std::array<float,4>& values) noexcept
    {
        for(std::size_t i=0;i<limiterPresets.size();++i)
        {
            bool matches=true;
            for(std::size_t j=0;j<values.size();++j)
                if(!std::isfinite(values[j])||std::abs(values[j]-limiterPresets[i].values[j])>.001f)
                    matches=false;
            if(matches)return static_cast<int>(i+1);
        }
        return 0;
    }
}
