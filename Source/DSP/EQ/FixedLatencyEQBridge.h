#pragma once
#include "PhaseHybridSlotEngine.h"
#include "LinearMatrixConvolver.h"
#include "StagedSpectralEngine.h"
#include <limits>
#include <atomic>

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
    struct DynamicFrame {
        std::array<AdaptiveRoutedDynamicDetector::PreparedControls,slotCount> controls{};
        std::array<AdaptiveSettings,slotCount> adaptive{};
        std::array<double,slotCount> gain{};
        std::array<PreparedDynamicGeometry,slotCount> geometry{};
        std::uint64_t revision=0;
    };
    static constexpr unsigned messageCount=4,noMessage=messageCount;
    std::array<DynamicFrame,messageCount> messages{};
    std::array<std::atomic<bool>,messageCount> free{};
    std::atomic<unsigned> pending{noMessage};
    std::uint64_t nextRevision=0,adopted=0;
    std::array<double,slotCount> liveHz{},liveQ{};
    AdaptiveHybridConfiguration dynamicTopology{};
    std::array<bool,slotCount> dynamicActive{};
    double controlRate=0.;bool dynamicRoute=false;
    void releaseMessage(unsigned i) noexcept {free[i].store(true,std::memory_order_release);}
    void pollDynamic() noexcept {
        if(!dynamicRoute||pending.load(std::memory_order_acquire)==noMessage||state->hybrid->geometryBusy())return;
        const auto i=pending.exchange(noMessage,std::memory_order_acq_rel);if(i==noMessage)return;
        const auto& f=messages[i];
        for(unsigned j=0;j<slotCount;++j)if(dynamicActive[j]){
            const auto& p=f.geometry[j];
            if(p.slot.hz!=liveHz[j]||p.slot.q!=liveQ[j]){
                state->hybrid->adoptPreparedGeometry(j,p);liveHz[j]=p.slot.hz;liveQ[j]=p.slot.q;
            }else state->hybrid->adoptDynamicControls(j,f.controls[j],f.gain[j],f.adaptive[j]);
        }
        adopted=f.revision;releaseMessage(i);
    }
    struct StaticFrame {std::array<PreparedStaticGainSlot,slotCount> slots{};std::uint64_t revision=0;};
    std::array<StaticFrame,messageCount> staticMessages{};
    std::array<std::atomic<bool>,messageCount> staticFree{};
    std::atomic<unsigned> staticPending{noMessage};
    std::array<bool,slotCount> staticEditable{};
    std::uint64_t nextStaticRevision=0,staticAdopted=0;
    void releaseStaticMessage(unsigned i) noexcept {staticFree[i].store(true,std::memory_order_release);}
    void pollStatic() noexcept {
        if(!dynamicRoute||staticPending.load(std::memory_order_acquire)==noMessage||state->hybrid->staticGainBusy())return;
        const auto i=staticPending.exchange(noMessage,std::memory_order_acq_rel);if(i==noMessage)return;
        const auto& f=staticMessages[i];
        for(unsigned j=0;j<slotCount;++j)if(staticEditable[j])state->hybrid->adoptStaticGainSlot(j,f.slots[j]);
        staticAdopted=f.revision;releaseStaticMessage(i);
    }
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
                    if(!s->hybrid->configure(fs,ch,c.eq,c.mode==HostEQMode::minimum?PhaseMode::minimum:PhaseMode::analogExperimental,c.mode==HostEQMode::minimum&&c.spectralEnabled))return false;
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
            state=std::move(s);
            dynamicTopology=c.eq;controlRate=fs;dynamicRoute=c.mode==HostEQMode::minimum&&c.spectralEnabled;
            for(unsigned i=0;i<slotCount;++i){dynamicActive[i]=c.eq.audio.slots[i].enabled&&c.eq.dynamics[i].enabled;
                liveHz[i]=c.eq.audio.slots[i].hz;liveQ[i]=c.eq.audio.slots[i].q;}
            pending.store(noMessage,std::memory_order_relaxed);for(auto& x:free)x.store(true,std::memory_order_relaxed);
            for(unsigned i=0;i<slotCount;++i){const auto& b=c.eq.audio.slots[i];staticEditable[i]=b.enabled&&!c.eq.dynamics[i].enabled&&localStaticGainShape(b.shape);}
            staticPending.store(noMessage,std::memory_order_relaxed);for(auto& x:staticFree)x.store(true,std::memory_order_relaxed);
            nextStaticRevision=staticAdopted=0;nextRevision=adopted=0;return true;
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
    // Control owner only. Only dynamic controls are submitted; the host
    // classifier excludes changes to static audio and spectral settings.
    bool submitDynamicControls(const AdaptiveHybridConfiguration& cfg) noexcept {
        if(!dynamicRoute)return false;
        DynamicFrame f;bool any=false;
        for(unsigned i=0;i<slotCount;++i){
            const auto& b=cfg.audio.slots[i];const auto& d=cfg.dynamics[i];
            const auto& a=dynamicTopology.audio.slots[i];const auto& old=dynamicTopology.dynamics[i];
            if((b.enabled&&d.enabled)!=dynamicActive[i])return false;
            if(!dynamicActive[i])continue;
            any=true;auto detector=d.detector;detector.placement=b.placement;
            if(b.shape!=a.shape||b.placement!=a.placement||b.shelfSlope!=a.shelfSlope||b.order!=a.order||
               detector.hz!=b.hz||detector.q!=b.q||detector.mode!=old.detector.mode||detector.controlFrames!=old.detector.controlFrames||
               !std::isfinite(b.gainDb)||std::abs(b.gainDb)>30.||!AdaptiveRoutedDynamicDetector::prepareControls(controlRate,detector,d.source,d.adaptive,f.controls[i]))return false;
            if(!f.geometry[i].prepare(controlRate,state->width,b,d))return false;
            f.gain[i]=b.gainDb;f.adaptive[i]=d.adaptive;
        }
        if(!any)return false;
        unsigned i=noMessage;for(unsigned j=0;j<messageCount;++j){bool expected=true;if(free[j].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){i=j;break;}}
        if(i==noMessage)return false;
        f.revision=++nextRevision;messages[i]=f;
        const auto old=pending.exchange(i,std::memory_order_acq_rel);if(old!=noMessage)releaseMessage(old);return true;
    }
    // Separate complete static frame; no changes to the dynamic or spectral mailboxes.
    bool submitStaticGainControls(const AdaptiveHybridConfiguration& cfg) noexcept {
        if(!dynamicRoute||cfg.audio.order!=dynamicTopology.audio.order)return false;
        StaticFrame f;bool any=false;
        for(unsigned i=0;i<slotCount;++i){
            const auto& b=cfg.audio.slots[i];const auto& a=dynamicTopology.audio.slots[i];
            if((b.enabled&&!cfg.dynamics[i].enabled&&localStaticGainShape(b.shape))!=staticEditable[i])return false;
            if(!staticEditable[i])continue;
            any=true;
            if(b.shape!=a.shape||b.placement!=a.placement||b.shelfSlope!=a.shelfSlope||b.order!=a.order||
               !f.slots[i].prepare(controlRate,state->width,b))return false;
        }
        if(!any)return false;
        unsigned i=noMessage;for(unsigned j=0;j<messageCount;++j){bool expected=true;if(staticFree[j].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){i=j;break;}}
        if(i==noMessage)return false;
        f.revision=++nextStaticRevision;staticMessages[i]=f;
        const auto old=staticPending.exchange(i,std::memory_order_acq_rel);if(old!=noMessage)releaseStaticMessage(old);return true;
    }
    // Audio owner only. Independent mailbox revisions are monotonic within
    // a bank. The sum denotes adoption progress, not a host request ID.
    std::uint64_t incrementalRevision() const noexcept {return adopted+staticAdopted+(state&&state->spectral?state->spectral->timingRevision():0);}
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
        for(int off=0;off<n;){pollDynamic();pollStatic();const int k=std::min(n-off,static_cast<int>(cap));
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
