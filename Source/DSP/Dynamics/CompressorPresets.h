#pragma once
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::dynamics {
// Factory response settings in host units. Preserve makeup, link and bypass.
struct CompressorPreset {
    const char* name;
    std::array<float,7> values; // threshold, ratio, knee, attack, release, mix %, detector (Peak=0, RMS=1)
};
inline constexpr std::array<CompressorPreset,6> compressorPresets{{
    {"Transparent Master", {-12.f,1.5f,6.f,30.f,150.f,100.f,1.f}},
    {"Mastering Glue", {-18.f,2.f,6.f,30.f,100.f,100.f,1.f}},
    {"Gentle Dynamics", {-20.f,1.5f,12.f,50.f,200.f,100.f,1.f}},
    {"Punch", {-18.f,4.f,3.f,25.f,80.f,100.f,0.f}},
    {"Peak Control", {-10.f,4.f,2.f,1.f,60.f,100.f,0.f}},
    {"Parallel Compression", {-24.f,8.f,3.f,5.f,100.f,35.f,0.f}}
}};
inline constexpr const CompressorPreset* compressorPresetForId(int id) noexcept {
    return id>0 && static_cast<std::size_t>(id)<=compressorPresets.size()
        ? &compressorPresets[static_cast<std::size_t>(id-1)] : nullptr;
}
inline int matchCompressorPreset(const std::array<float,7>& values) noexcept {
    for(std::size_t i=0;i<compressorPresets.size();++i) {
        bool match=true;
        for(std::size_t j=0;j<values.size();++j)
            if(!std::isfinite(values[j]) || std::abs(values[j]-compressorPresets[i].values[j])>.001f) match=false;
        if(match) return static_cast<int>(i+1);
    }
    return 0;
}
} // namespace synthcat::dynamics
