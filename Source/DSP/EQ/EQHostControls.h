#pragma once
#include "PhaseHybridSlotEngine.h"
namespace synthcat::eq {
// Append-only experimental host mapping. Existing SMT IDs never change.
enum Field : unsigned { enabled, shape, placement, hz, gain, q, shelf, order, dynamic, source, detector, threshold, ratio, knee, attack, release, range, rms, autoThreshold, autoTiming, fieldCount };
struct FieldSpec {const char* id;const char* name;float lo,hi,step,initial;const char* unit;};
inline constexpr std::array<FieldSpec,fieldCount> hostFields{{
 {"enabled","Enabled",0,1,1,0,""},{"shape","Shape",0,9,1,0,""},{"placement","Placement",0,4,1,0,""},
 {"frequency","Frequency",10,30000,0,1000,"Hz"},{"gain","Gain",-30,30,.1f,0,"dB"},{"q","Q",.1f,30,0,.70710678f,""},
 {"shelf_slope","Shelf S",.1f,1,.01f,1,""},{"order","Order",1,16,.5f,2,""},{"dynamic","Dynamic",0,1,1,0,""},
 {"source","Detector Source",0,2,1,0,""},{"detector","Detector",0,1,1,0,""},{"threshold","Threshold",-100,0,.1f,-24,"dBFS"},
 {"ratio","Ratio",1,40,.1f,4,":1"},{"knee","Knee",0,24,.1f,6,"dB"},{"attack","Attack",.01f,1000,0,10,"ms"},
 {"release","Release",1,5000,0,100,"ms"},{"range","Range",-30,30,.1f,-6,"dB"},{"rms","RMS Time",1,1000,0,30,"ms"},
 {"auto_threshold","Auto Threshold",0,1,1,0,""},{"auto_timing","Auto Timing",0,1,1,0,""}
}};
inline constexpr const char* hostBypassId="eq_bypass";
inline constexpr const char* hostPhaseId="eq_phase";
using HostBandValues=std::array<float,fieldCount>;
struct HostControls {
    float phase=0;
    std::array<HostBandValues,slotCount> bands{};
    HostControls() noexcept {for(auto& b:bands)for(unsigned i=0;i<fieldCount;++i)b[i]=hostFields[i].initial;}
    bool operator==(const HostControls& other) const noexcept {
        const auto same=[](float a,float b){return a==b||(std::isnan(a)&&std::isnan(b));};
        if(!same(phase,other.phase))return false;
        for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<fieldCount;++j)if(!same(bands[i][j],other.bands[i][j]))return false;
        return true;
    }
};
inline bool decodeHostControls(const HostControls& in,unsigned channels,AdaptiveHybridConfiguration& out,PhaseMode& phase) noexcept {
    if((channels!=1&&channels!=2)||(in.phase!=0.f&&in.phase!=1.f))return false;
    AdaptiveHybridConfiguration next;
    for(unsigned i=0;i<slotCount;++i){const auto& b=in.bands[i];
        for(unsigned j=0;j<fieldCount;++j){const auto& f=hostFields[j];if(!std::isfinite(b[j])||b[j]<f.lo||b[j]>f.hi)return false;}
        for(unsigned j:{enabled,shape,placement,dynamic,source,detector,autoThreshold,autoTiming})if(std::floor(b[j])!=b[j])return false;
        auto& s=next.audio.slots[i];s.enabled=b[enabled]!=0;s.shape=static_cast<SlotShape>(static_cast<unsigned>(b[shape]));s.placement=static_cast<Placement>(static_cast<unsigned>(b[placement]));s.hz=b[hz];s.gainDb=b[gain];s.q=b[q];s.shelfSlope=b[shelf];s.order=b[order];
        auto& d=next.dynamics[i];d.enabled=s.enabled&&b[dynamic]!=0;d.source=static_cast<KeySource>(static_cast<unsigned>(b[source]));
        d.detector.mode=static_cast<DynamicDetectorMode>(static_cast<unsigned>(b[detector]));d.detector.hz=s.hz;d.detector.q=s.q;d.detector.placement=s.placement;
        d.detector.thresholdDb=b[threshold];d.detector.ratio=b[ratio];d.detector.kneeDb=b[knee];d.detector.attackMs=std::max(.01,double(b[attack]));d.detector.releaseMs=b[release];d.detector.rangeDb=b[range];d.detector.rmsMs=b[rms];d.adaptive.autoThreshold=b[autoThreshold]!=0;d.adaptive.autoTiming=b[autoTiming]!=0;
        // Validate even disabled slots to match the kernel contract. Float's
        // representation of 0.1 is slightly ABOVE the double lower bound.
        if(!validDynamicSettings(d.detector)||!validAdaptiveSettings(d.adaptive))return false;
        if(s.enabled&&channels==1&&s.placement!=Placement::stereo&&s.placement!=Placement::left)return false;
        if(d.enabled&&s.shape!=SlotShape::bell&&s.shape!=SlotShape::lowShelf&&s.shape!=SlotShape::highShelf)return false;
        if(s.shape==SlotShape::notch||s.shape==SlotShape::bandPass){if(std::fmod(s.order,2.)!=0.)return false;}
        if(s.shape==SlotShape::allPass&&std::floor(s.order)!=s.order)return false;
    }
    phase=in.phase==0?PhaseMode::minimum:PhaseMode::analogExperimental;out=next;return true;
}
}
