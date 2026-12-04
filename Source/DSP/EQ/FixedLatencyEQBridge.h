#pragma once
#include "PhaseHybridSlotEngine.h"
#include "LinearMatrixConvolver.h"
#include "StagedSpectralEngine.h"
#include <limits>

namespace synthcat::eq {
// 8.9b. Stopped-prepare topology candidate. Audio-thread-only process/reset.
// The chain owns bypass and host PDC; do not change topology while running.
enum class HostEQMode : unsigned { minimum, analogExperimental, linear };
struct FixedEQConfiguration {
    HostEQMode mode=HostEQMode::minimum;
    AdaptiveHybridConfiguration eq{};
    LinearResolution resolution=LinearResolution::medium;
    unsigned partition=256;
    bool spectralEnabled=false;
    unsigned fft=2048, overlap=4;
    SpectralBandConfiguration spectral{};
    // Runtime identity map, not serialized. Sentinel slotCount = no lane.
    std::array<unsigned,slotCount> spectralNodeLane=[] {std::array<unsigned,slotCount> a{};a.fill(slotCount);return a;}();
};
class FixedLatencyEQBridge {
    struct State {
        unsigned width=0,baseDelay=0,spectralDelay=0;
        std::unique_ptr<PhaseHybridSlotEngine> hybrid;
        std::unique_ptr<LinearMatrixConvolver> linear;
        std::unique_ptr<StagedSpectralEngine> spectral;
    };
    std::unique_ptr<State> state;
    static constexpr unsigned cap=256;
    std::array<double,cap> l{},r{};
    std::array<KeyPair,cap> baseKeys{},spectralKeys{};
    static float toFloat(double x) noexcept {
        return std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max()?static_cast<float>(x):0.f;
    }
public:
    // Strong rejection guarantee; allocate and design only while stopped.
    bool prepare(double fs,unsigned ch,const FixedEQConfiguration& c) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||(ch!=1&&ch!=2))return false;
        try {
            auto s=std::make_unique<State>();s->width=ch;
            switch(c.mode){
                case HostEQMode::minimum:case HostEQMode::analogExperimental:
                    s->hybrid=std::make_unique<PhaseHybridSlotEngine>();
                    if(!s->hybrid->configure(fs,ch,c.eq,c.mode==HostEQMode::minimum?PhaseMode::minimum:PhaseMode::analogExperimental))return false;
                    break;
                case HostEQMode::linear:
                    s->linear=std::make_unique<LinearMatrixConvolver>();
                    if(!s->linear->configure(fs,ch,c.eq,c.resolution,c.partition))return false;
                    s->baseDelay=s->linear->latency();break;
                default:return false;
            }
            if(c.spectralEnabled){
                s->spectral=std::make_unique<StagedSpectralEngine>();
                if(!s->spectral->prepare(fs,c.fft,c.overlap,ch,c.spectral))return false;
                s->spectralDelay=s->spectral->latency();
            }
            state=std::move(s);return true;
        }catch(...){return false;}
    }
    unsigned channels() const noexcept{return state?state->width:0;}
    unsigned baseLatency() const noexcept{return state?state->baseDelay:0;}
    unsigned spectralLatency() const noexcept{return state?state->spectralDelay:0;}
    unsigned latencySamples() const noexcept{return baseLatency()+spectralLatency();}
    // Audio owner only; never hand the pointer to a UI reader.
    AdaptiveHybridReading reading(unsigned id) const noexcept {return state&&state->hybrid?state->hybrid->reading(id):AdaptiveHybridReading{};}
    const StagedSpectralEngine* spectralEngine() const noexcept {return state?state->spectral.get():nullptr;}
    void selectSpectralDisplayLane(unsigned lane) noexcept {if(state&&state->spectral)state->spectral->selectDisplayLane(lane);}
    // Control producer; the spectral engine pointer is stable until stopped prepare.
    bool submitSpectralTiming(const SpectralBandConfiguration& cfg,bool allowEnvelope=false) noexcept {return state&&state->spectral&&state->spectral->submitTiming(cfg,allowEnvelope);}
    void reset() noexcept {
        if(!state)return;
        if(state->hybrid)state->hybrid->reset();
        if(state->linear)state->linear->reset();
        if(state->spectral)state->spectral->reset();
    }
    // Reader(offset, extraPrefix) returns keys aligned to that stage's input.
    // Internal is the actual programme at each stage. External/PRE never mixed in.
    template<class Reader> bool processFloat(float* const* ch,int count,int n,Reader&& read) noexcept {
        if(!state||count!=static_cast<int>(state->width)||n<0)return false;
        if(n==0)return true;
        if(!ch||!ch[0]||(count==2&&(!ch[1]||ch[0]==ch[1])))return false;
        auto& s=*state;
        // Fixed topology: no dynamic detectors means no conventional keys;
        // the spectral engine knows which auxiliary analyses were prepared.
        const bool baseNeedsKeys=s.hybrid&&s.hybrid->dynamicSlots()!=0;
        const bool spectralNeedsKeys=s.spectral&&s.spectral->usesAuxiliaryKeys();
        for(int off=0;off<n;){const int k=std::min(n-off,static_cast<int>(cap));
            for(int j=0;j<k;++j){l[j]=ch[0][off+j];if(count==2)r[j]=ch[1][off+j];
                if(baseNeedsKeys)baseKeys[j]=read(off+j,0u);
                if(spectralNeedsKeys)spectralKeys[j]=baseNeedsKeys&&s.baseDelay==0?baseKeys[j]:read(off+j,s.baseDelay);
            }
            auto* right=count==2?r.data():nullptr;
            if(s.hybrid)s.hybrid->processBlock(l.data(),right,k,baseNeedsKeys?baseKeys.data():nullptr);
            if(s.linear)s.linear->process(l.data(),right,k);
            if(s.spectral)s.spectral->process(l.data(),right,k,spectralNeedsKeys?spectralKeys.data():nullptr);
            for(int j=0;j<k;++j){ch[0][off+j]=toFloat(l[j]);if(count==2)ch[1][off+j]=toFloat(r[j]);}
            off+=k;
        }
        return true;
    }
    bool process(float* const* ch,int count,int n) noexcept {
        return processFloat(ch,count,n,[](int,unsigned) noexcept{return KeyPair{};});
    }
    bool processHistory(float* const* ch,int count,int n,const dsp::SidechainHistory& history,int prefix,int offset=0) noexcept {
        using H=dsp::SidechainHistory;
        if(prefix<0||prefix>H::maxDelay||baseLatency()>static_cast<unsigned>(H::maxDelay-prefix)||offset<0||offset>H::maxChunk||n<0||n>H::maxChunk-offset)return false;
        return processFloat(ch,count,n,[&](int i,unsigned extra) noexcept {
            const int d=prefix+static_cast<int>(extra);
            const auto p=history.read(H::Source::pre,d,offset+i),e=history.read(H::Source::external,d,offset+i);
            return KeyPair{{p.left,p.right,p.channels},{e.left,e.right,e.channels}};
        });
    }
};
}
