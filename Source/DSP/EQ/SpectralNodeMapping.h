#pragma once
#include "FixedEQHostControls.h"
namespace synthcat::eq {
// Candidate compiler for a future append-only spectral-mode parameter per band.
// Preserve all 24 legacy region identities; share the existing 24 DSP lanes.
using SpectralNodeModes=std::array<float,slotCount>;
inline constexpr unsigned noSpectralLane=slotCount;
struct SpectralNodePlan {
    FixedEQConfiguration config{};
    std::array<unsigned,slotCount> nodeLane{},legacyLane{};
    SpectralNodePlan() noexcept {nodeLane.fill(noSpectralLane);legacyLane.fill(noSpectralLane);}
};
enum class SpectralNodeResult { ok,invalid,unsupported,capacity };
inline SpectralNodeResult compileSpectralNodes(const FixedHostControls& raw,const SpectralNodeModes& modes,double fs,unsigned width,SpectralNodePlan& out) noexcept {
    SpectralNodePlan next;
    if(!decodeFixedHostControls(raw,fs,width,next.config))return SpectralNodeResult::invalid;
    std::array<bool,slotCount> reserved{};
    bool active=false;
    for(unsigned i=0;i<slotCount;++i){
        if(modes[i]!=0.f&&modes[i]!=1.f)return SpectralNodeResult::invalid;
        reserved[i]=raw.spectral[i][spEnabled]!=0.f;
        if(reserved[i])next.legacyLane[i]=i;
        if(modes[i]==0.f)continue;
        const auto& b=raw.base.bands[i];
        // First increment: stereo-linked attenuation only; do not silently
        // reinterpret conventional dynamics, adaptive controls or expansion.
        if(b[shape]>2.f||b[placement]!=0.f||b[dynamic]!=0.f||b[range]>0.f||b[autoThreshold]!=0.f||b[autoTiming]!=0.f)return SpectralNodeResult::unsupported;
        if(b[enabled]!=0.f){if(b[hz]>fs*.5)return SpectralNodeResult::unsupported;active=true;}
    }
    if(!active){out=next;return SpectralNodeResult::ok;}
    // Starting the stage for a node must not awaken globally bypassed regions.
    if(!next.config.spectralEnabled)for(auto& b:next.config.spectral)b.enabled=false;
    next.config.spectralEnabled=true;
    for(unsigned i=0;i<slotCount;++i){
        const auto& b=raw.base.bands[i];if(modes[i]==0.f||b[enabled]==0.f)continue;
        unsigned lane=0;while(lane<slotCount&&reserved[lane])++lane;
        if(lane==slotCount)return SpectralNodeResult::capacity;
        reserved[lane]=true;next.nodeLane[i]=lane;next.config.spectralNodeLane[i]=lane;
        SpectralBandSettings settings;settings.enabled=true;settings.source=static_cast<KeySource>(unsigned(b[source]));
        settings.envelope={static_cast<SpectralEnvelopeShape>(1u+unsigned(b[shape])),b[hz],std::max(.1,double(b[q]))};
        auto& d=settings.dynamics;d.lowHz=0.;d.highHz=fs*.5;d.ratio=b[ratio];d.maxCutDb=-double(b[range]);d.attackMs=std::max(.01,double(b[attack]));d.releaseMs=b[release];
        next.config.spectral[lane]=settings;
    }
    out=next;return SpectralNodeResult::ok;
}
inline bool decodeUnifiedHostControls(const FixedHostControls& raw,double fs,unsigned width,FixedEQConfiguration& out) noexcept {
    SpectralNodePlan plan;
    if(compileSpectralNodes(raw,raw.nodeModes,fs,width,plan)!=SpectralNodeResult::ok)return false;
    out=plan.config;return true;
}
}
