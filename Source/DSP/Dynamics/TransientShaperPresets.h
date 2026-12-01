#pragma once
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::dynamics {
// Factory starting points in host units; bypass and all other modules stay unchanged.
struct TransientShaperPreset {
    const char* name;
    std::array<float,3> values; // attack dB, sustain dB, mix %
};
inline constexpr std::array<TransientShaperPreset,6> transientShaperPresets{{
    {"Neutral", {0.f,0.f,100.f}},
    {"Mastering Punch", {3.f,-1.f,75.f}},
    {"Soft Attack", {-4.f,0.f,100.f}},
    {"Drum Definition", {6.f,-4.f,75.f}},
    {"Sustain Lift", {0.f,4.f,75.f}},
    {"Tight Tails", {0.f,-6.f,100.f}}
}};
inline constexpr const TransientShaperPreset* transientPresetForId(int id) noexcept {
    return id>0 && static_cast<std::size_t>(id)<=transientShaperPresets.size()
        ? &transientShaperPresets[static_cast<std::size_t>(id-1)] : nullptr;
}
inline int matchTransientPreset(const std::array<float,3>& values) noexcept {
    for(std::size_t i=0;i<transientShaperPresets.size();++i) {
        bool match=true;
        for(std::size_t j=0;j<values.size();++j)
            if(!std::isfinite(values[j]) || std::abs(values[j]-transientShaperPresets[i].values[j])>.001f) match=false;
        if(match)return static_cast<int>(i+1);
    }
    return 0;
}
} // namespace synthcat::dynamics
