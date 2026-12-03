#pragma once
#include "EQHostControls.h"
#include "FixedLatencyEQBridge.h"
namespace synthcat::eq {
// Fixed topology controls: append only, all applied on stopped prepare.
enum FixedField : unsigned { linearResolution, linearPartition, spectralEnabled, spectralFFT, spectralOverlap, fixedFieldCount };
inline constexpr std::array<FieldSpec,fixedFieldCount> fixedFields{{
 {"eq_linear_resolution","EQ Linear Resolution",0,2,1,1,""},
 {"eq_linear_partition","EQ Linear Partition",0,2,1,1,""},
 {"eq_spectral_enabled","EQ Spectral Enabled",0,1,1,0,""},
 {"eq_spectral_fft","EQ Spectral FFT",0,3,1,1,""},
 {"eq_spectral_overlap","EQ Spectral Overlap",0,2,1,1,""}
}};
enum SpectralField : unsigned { spEnabled,spSource,spLow,spHigh,spProminence,spRatio,spCut,spGate,spAttack,spRelease,spLink,spRadius,spGuard,spSmooth,spFieldCount };
inline constexpr std::array<FieldSpec,spFieldCount> spFields{{
 {"enabled","Enabled",0,1,1,0,""},{"source","Source",0,2,1,0,""},
 {"low","Low",0,30000,0,200,"Hz"},{"high","High",0,30000,0,8000,"Hz"},
 {"prominence","Prominence",0,60,.1f,6,"dB"},{"ratio","Ratio",1,40,.1f,4,":1"},
 {"max_cut","Maximum Cut",0,30,.1f,12,"dB"},{"gate","Gate",-120,0,.1f,-90,"dBFS"},
 {"attack","Attack",.01f,1000,0,20,"ms"},{"release","Release",1,5000,0,120,"ms"},
 {"link","Stereo Link",0,100,.1f,100,"%"},{"radius","Radius",2,64,1,12,"bins"},
 {"guard","Guard",0,63,1,2,"bins"},{"smooth","Smoothing",0,8,1,2,"bins"}
}};
struct FixedHostControls {
    HostControls base;
    std::array<float,slotCount> nodeModes{}; // append-only host spectral mode, neutral by default
    std::array<float,fixedFieldCount> global{};
    std::array<std::array<float,spFieldCount>,slotCount> spectral{};
    FixedHostControls() noexcept {for(unsigned j=0;j<fixedFieldCount;++j)global[j]=fixedFields[j].initial;for(auto& b:spectral)for(unsigned j=0;j<spFieldCount;++j)b[j]=spFields[j].initial;}
};
inline bool fieldValid(float v,const FieldSpec& f) noexcept {return std::isfinite(v)&&v>=f.lo&&v<=f.hi;}
inline bool decodeFixedHostControls(const FixedHostControls& in,double fs,unsigned width,FixedEQConfiguration& out) noexcept {
    if(!std::isfinite(fs)||fs<8000||fs>384000||!(in.base.phase==0||in.base.phase==1||in.base.phase==2))return false;
    auto base=in.base; if(base.phase==2)base.phase=0;
    FixedEQConfiguration c;PhaseMode phase;
    if(!decodeHostControls(base,width,c.eq,phase))return false;
    c.mode=static_cast<HostEQMode>(static_cast<unsigned>(in.base.phase));
    for(unsigned j=0;j<fixedFieldCount;++j)if(!fieldValid(in.global[j],fixedFields[j])||std::floor(in.global[j])!=in.global[j])return false;
    c.resolution=static_cast<LinearResolution>(static_cast<unsigned>(in.global[linearResolution]));
    c.partition=128u<<static_cast<unsigned>(in.global[linearPartition]);
    c.spectralEnabled=in.global[spectralEnabled]!=0;
    c.fft=1024u<<static_cast<unsigned>(in.global[spectralFFT]);c.overlap=2u<<static_cast<unsigned>(in.global[spectralOverlap]);
    for(unsigned i=0;i<slotCount;++i){const auto& b=in.spectral[i];
        for(unsigned j=0;j<spFieldCount;++j)if(!fieldValid(b[j],spFields[j]))return false;
        for(unsigned j:{spEnabled,spSource,spRadius,spGuard,spSmooth})if(std::floor(b[j])!=b[j])return false;
        if(b[spLow]>b[spHigh]||b[spGuard]>=b[spRadius])return false;
        auto& dst=c.spectral[i];auto& s=dst.dynamics;
        // A region wholly above Nyquist is inactive, not a Nyquist-bin detector.
        dst.enabled=b[spEnabled]!=0&&b[spLow]<=fs*.5;
        dst.source=static_cast<KeySource>(static_cast<unsigned>(b[spSource]));
        s.lowHz=std::min(double(b[spLow]),fs*.5);s.highHz=std::min(double(b[spHigh]),fs*.5);
        s.prominenceDb=b[spProminence];s.ratio=b[spRatio];s.maxCutDb=b[spCut];s.gateDb=b[spGate];
        s.attackMs=std::max(.01,double(b[spAttack]));s.releaseMs=b[spRelease];s.link=double(b[spLink])/100.;
        s.radius=static_cast<unsigned>(b[spRadius]);s.guard=static_cast<unsigned>(b[spGuard]);s.smooth=static_cast<unsigned>(b[spSmooth]);
        if(c.mode==HostEQMode::linear&&c.eq.audio.slots[i].enabled&&(c.eq.dynamics[i].enabled||c.eq.audio.slots[i].shape==SlotShape::allPass))return false;
    }
    out=c;return true;
}
}
