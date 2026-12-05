#pragma once
#include "CompressorStyle.h"
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::dynamics {
// Factory response settings in host units. Preserve makeup, link, bypass,
// sidechain configuration, Auto Release and prepare-only Lookahead.
struct CompressorPreset {
    const char* name;
    std::array<float,7> values; // threshold, ratio, knee, attack, release, mix %, detector (Peak=0, RMS=1)
    int style=-1; // -1 preserves the selected style; 0..4 select a model.
};
inline constexpr std::array<CompressorPreset,21> compressorPresets{{
    {"Transparent Master", {-12.f,1.5f,6.f,30.f,150.f,100.f,1.f}},
    {"Mastering Glue", {-18.f,2.f,6.f,30.f,100.f,100.f,1.f}},
    {"Gentle Dynamics", {-20.f,1.5f,12.f,50.f,200.f,100.f,1.f}},
    {"Punch", {-18.f,4.f,3.f,25.f,80.f,100.f,0.f}},
    {"Peak Control", {-10.f,4.f,2.f,1.f,60.f,100.f,0.f}},
    {"Parallel Compression", {-24.f,8.f,3.f,5.f,100.f,35.f,0.f}},
    {"Digital | Clean Master", {-14.f,1.3f,8.f,35.f,180.f,100.f,1.f},0},
    {"Digital | Peak Tamer", {-8.f,3.f,2.f,0.5f,50.f,100.f,0.f},0},
    {"Digital | Gentle Bus", {-19.f,1.7f,9.f,25.f,140.f,100.f,1.f},0},
    {"VCA | Stereo Glue", {-16.f,2.f,4.f,25.f,100.f,100.f,1.f},1},
    {"VCA | Punch Bus", {-21.f,4.f,3.f,20.f,75.f,100.f,0.f},1},
    {"VCA | Parallel Bus", {-26.f,6.f,4.f,8.f,90.f,40.f,0.f},1},
    {"Opto | Vocal Leveler", {-22.f,3.f,12.f,15.f,200.f,100.f,1.f},2},
    {"Opto | Smooth Bass", {-20.f,2.5f,9.f,18.f,160.f,100.f,1.f},2},
    {"Opto | Gentle Master", {-17.f,1.8f,16.f,45.f,250.f,100.f,1.f},2},
    {"FET | Drum Punch", {-20.f,4.f,2.f,12.f,60.f,100.f,0.f},3},
    {"FET | Fast Vocal", {-23.f,5.f,3.f,1.5f,80.f,100.f,0.f},3},
    {"FET | Parallel Drums", {-28.f,10.f,1.f,3.f,55.f,35.f,0.f},3},
    {"Vari-Mu | Mastering Silk", {-18.f,2.f,14.f,40.f,240.f,100.f,1.f},4},
    {"Vari-Mu | Warm Bus", {-22.f,2.5f,18.f,30.f,180.f,100.f,1.f},4},
    {"Vari-Mu | Gentle Lift", {-25.f,3.f,20.f,50.f,300.f,65.f,1.f},4}
}};
inline constexpr const CompressorPreset* compressorPresetForId(int id) noexcept {
    return id>0 && static_cast<std::size_t>(id)<=compressorPresets.size()
        ? &compressorPresets[static_cast<std::size_t>(id-1)] : nullptr;
}
inline int matchCompressorPreset(const std::array<float,7>& values,int style=-1) noexcept {
    for(std::size_t i=0;i<compressorPresets.size();++i) {
        const auto& preset=compressorPresets[i];
        if(preset.style>=0&&preset.style!=style)continue;
        bool match=true;
        for(std::size_t j=0;j<values.size();++j)
            if(!std::isfinite(values[j]) || std::abs(values[j]-preset.values[j])>.001f) match=false;
        if(match) return static_cast<int>(i+1);
    }
    return 0;
}
} // namespace synthcat::dynamics
