#pragma once
#include "SpectralNodeMapping.h"
#include "AutomaticEQBridge.h"
#include <mutex>
namespace synthcat::eq {
inline constexpr const char* hostBudgetId="eq_latency_budget";
inline constexpr std::array<unsigned,4> reservedBudgets{{0,4096,12000,AutomaticEQBridge::maxBudget}};
// Mastering preview: the factory preset bank fits inside this constant PDC.
// This is not a dynamic latency renegotiation; existing saved choices remain valid.
inline constexpr int factoryPresetBudgetChoice=2;
struct AutomaticHostControls {
    FixedHostControls fixed;
    float budgetChoice=0; // 0 = minimum required at prepare, others fixed reservations
    bool operator==(const AutomaticHostControls& b) const noexcept {
        const auto same=[](float x,float y){return x==y||(std::isnan(x)&&std::isnan(y));};
        if(!same(budgetChoice,b.budgetChoice)||!(fixed.base==b.fixed.base))return false;
        for(unsigned i=0;i<slotCount;++i)if(!same(fixed.nodeModes[i],b.fixed.nodeModes[i]))return false;
        for(unsigned j=0;j<fixedFieldCount;++j)if(!same(fixed.global[j],b.fixed.global[j]))return false;
        for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<spFieldCount;++j)if(!same(fixed.spectral[i][j],b.fixed.spectral[i][j]))return false;
        return true;
    }
};
// Only skip parameters that are not consulted by the prepared DSP topology.
// Compare after full host decoding, so invalid dormant values still reject.
// Keep the full raw snapshot in APVTS: enabling a stage uses its saved values.
inline bool sameEffectiveHostRequest(const AutomaticHostControls& a,const AutomaticHostControls& b) noexcept {
    if(a.budgetChoice!=b.budgetChoice||!(a.fixed.base==b.fixed.base))return false;
    if(a.fixed.nodeModes!=b.fixed.nodeModes)return false;
    // New spectral modes may activate the stage even when legacy regions are globally off.
    // Conservatively compare all raw region/global fields when a node mode is present.
    for(auto mode:a.fixed.nodeModes)if(mode!=0.f)return a.fixed.global==b.fixed.global&&a.fixed.spectral==b.fixed.spectral;
    const auto& x=a.fixed.global;const auto& y=b.fixed.global;
    if(a.fixed.base.phase==2&&(x[linearResolution]!=y[linearResolution]||x[linearPartition]!=y[linearPartition]))return false;
    if(x[spectralEnabled]!=y[spectralEnabled])return false;
    if(x[spectralEnabled]==0)return true;
    if(x[spectralFFT]!=y[spectralFFT]||x[spectralOverlap]!=y[spectralOverlap])return false;
    for(unsigned i=0;i<slotCount;++i){const auto& u=a.fixed.spectral[i];const auto& v=b.fixed.spectral[i];
        if(u[spEnabled]!=v[spEnabled]||(u[spEnabled]!=0&&u!=v))return false;
    }
    return true;
}
// Compare a complete, already validated request after masking controls that
// cannot affect the currently prepared minimum-phase signal path. Keep the
// original raw snapshot for subsequent enable/gain changes and actual submits.
// A neutral static band is omitted by the hybrid/fixed static cascade; the
// standalone interactive bank keeps its neutral filter memories, so do not
// skip its geometry updates. Spectral nodes have independent audible masks.
inline AutomaticHostControls withoutDormantEdits(const AutomaticHostControls& next,const AutomaticHostControls& previous,AutomaticEQBridge::Kind kind) noexcept {
    auto comparable=next;
    if(next.fixed.base.phase!=0.f||previous.fixed.base.phase!=0.f||next.fixed.nodeModes!=previous.fixed.nodeModes)return comparable;
    for(unsigned i=0;i<slotCount;++i){
        auto& dst=comparable.fixed.base.bands[i];const auto& old=previous.fixed.base.bands[i];
        if(dst[enabled]!=old[enabled]||dst[shape]!=old[shape]||dst[placement]!=old[placement]||dst[dynamic]!=old[dynamic])continue;
        if(dst[enabled]==0.f){for(unsigned f:{hz,gain,q,shelf,threshold,ratio,knee,attack,release,range,rms})dst[f]=old[f];continue;}
        if(next.fixed.nodeModes[i]!=0.f||dst[dynamic]!=0.f)continue;
        // Conventional detector controls are not consulted by static bands.
        for(unsigned f:{source,detector,threshold,ratio,knee,attack,release,range,rms,autoThreshold,autoTiming})dst[f]=old[f];
        if((kind==AutomaticEQBridge::Kind::hybridIncremental||kind==AutomaticEQBridge::Kind::fixed)&&dst[shape]<=2.f&&dst[gain]==0.f&&old[gain]==0.f)
            for(unsigned f:{hz,q,shelf})dst[f]=old[f];
    }
    return comparable;
}
// A narrow incremental route: no changes to base audio, legacy regions,
// topology, source or shared detector settings. Only enabled spectral nodes
// may edit attack/release; their conventional dynamics flag is off.
inline bool spectralTimingOnly(const AutomaticHostControls& a,const AutomaticHostControls& b) noexcept {
    if(a.budgetChoice!=b.budgetChoice||a.fixed.base.phase!=b.fixed.base.phase||a.fixed.nodeModes!=b.fixed.nodeModes||a.fixed.global!=b.fixed.global||a.fixed.spectral!=b.fixed.spectral)return false;
    bool changed=false;
    for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<fieldCount;++j){
        if(a.fixed.base.bands[i][j]==b.fixed.base.bands[i][j])continue;
        if((j!=attack&&j!=release)||a.fixed.nodeModes[i]!=1.f||a.fixed.base.bands[i][enabled]==0.f||a.fixed.base.bands[i][dynamic]!=0.f)return false;
        changed=true;
    }
    return changed;
}
// A neutral minimum-phase Bell/shelf has no active static filter. Its
// frequency/Q may move without changing programme before spectral analysis.
// Mixed timing edits use the same complete snapshot. All other changes rebuild.
inline bool spectralMaskOnly(const AutomaticHostControls& a,const AutomaticHostControls& b) noexcept {
    if(a.budgetChoice!=b.budgetChoice||a.fixed.base.phase!=0.f||b.fixed.base.phase!=0.f||a.fixed.nodeModes!=b.fixed.nodeModes||a.fixed.global!=b.fixed.global||a.fixed.spectral!=b.fixed.spectral)return false;
    bool maskChanged=false;
    for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<fieldCount;++j){
        const auto& x=a.fixed.base.bands[i];const auto& y=b.fixed.base.bands[i];
        if(x[j]==y[j])continue;
        if(a.fixed.nodeModes[i]!=1.f||x[enabled]==0.f||x[dynamic]!=0.f)return false;
        if(j==attack||j==release)continue;
        if((j!=hz&&j!=q)||x[gain]!=0.f||y[gain]!=0.f||x[shape]>2.f)return false;
        maskChanged=true;
    }
    return maskChanged;
}
// Depth may split/join detector groups, but zero-depth activation and full
// state alias divergence still require the existing structural route.
inline bool spectralDepthOnly(const AutomaticHostControls& a,const AutomaticHostControls& b) noexcept {
    if(a.budgetChoice!=b.budgetChoice||a.fixed.base.phase!=b.fixed.base.phase||a.fixed.nodeModes!=b.fixed.nodeModes||a.fixed.global!=b.fixed.global||a.fixed.spectral!=b.fixed.spectral)return false;
    bool changed=false;
    for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<fieldCount;++j){
        const auto& x=a.fixed.base.bands[i];const auto& y=b.fixed.base.bands[i];
        if(x[j]==y[j])continue;
        if(a.fixed.nodeModes[i]!=1.f||x[enabled]==0.f||x[dynamic]!=0.f)return false;
        if(j==attack||j==release)continue;
        if(j==range){if(x[range]>=0.f||y[range]>=0.f||x[ratio]==1.f)return false;changed=true;continue;}
        if((j!=hz&&j!=q)||a.fixed.base.phase!=0.f||x[gain]!=0.f||y[gain]!=0.f||x[shape]>2.f)return false;
    }
    return changed;
}
// Only active conventional dynamic controls, including frequency and Q.
// The fixed-bank bridge prepares a spare filter/detector for geometry changes.
// This also excludes any simultaneous spectral edit, preserving independent
// mailbox coherence. Dormant fields have already been masked for comparison.
inline bool fixedDynamicControlsOnly(const AutomaticHostControls& a,const AutomaticHostControls& b) noexcept {
    if(a.budgetChoice!=b.budgetChoice||a.fixed.base.phase!=0.f||b.fixed.base.phase!=0.f||a.fixed.nodeModes!=b.fixed.nodeModes||a.fixed.global!=b.fixed.global||a.fixed.spectral!=b.fixed.spectral)return false;
    bool changed=false;
    for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<fieldCount;++j){
        const auto& x=a.fixed.base.bands[i];const auto& y=b.fixed.base.bands[i];if(x[j]==y[j])continue;
        if(a.fixed.nodeModes[i]!=0.f||x[enabled]!=1.f||y[enabled]!=1.f||x[dynamic]!=1.f||y[dynamic]!=1.f)return false;
        if(j!=hz&&j!=q&&j!=gain&&j!=source&&j!=threshold&&j!=ratio&&j!=knee&&j!=attack&&j!=release&&j!=range&&j!=rms&&j!=autoThreshold&&j!=autoTiming)return false;
        changed=true;
    }
    return changed;
}
// Only enabled ordinary minimum-phase gain shapes, with unchanged topology.
// Zero gain is supported; enable, shape, placement and slope changes are not.
inline bool fixedStaticGainOnly(const AutomaticHostControls& a,const AutomaticHostControls& b) noexcept {
    if(a.budgetChoice!=b.budgetChoice||a.fixed.base.phase!=0.f||b.fixed.base.phase!=0.f||a.fixed.nodeModes!=b.fixed.nodeModes||a.fixed.global!=b.fixed.global||a.fixed.spectral!=b.fixed.spectral)return false;
    bool changed=false;
    for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<fieldCount;++j){
        const auto& x=a.fixed.base.bands[i];const auto& y=b.fixed.base.bands[i];if(x[j]==y[j])continue;
        if(a.fixed.nodeModes[i]!=0.f||x[enabled]!=1.f||y[enabled]!=1.f||x[dynamic]!=0.f||y[dynamic]!=0.f||x[shape]>2.f||y[shape]>2.f)return false;
        if(j!=hz&&j!=gain&&j!=q)return false;
        changed=true;
    }
    return changed;
}
// Suppress raw parameter snapshots crossing a known bulk APVTS restore.
// This does not make ordinary parameter gestures atomic. Lifecycle prepare is
// still quiescent; a complete pre-restore snapshot may already be queued.
// The mutex serialises publication and restore entry only on non-audio threads.
class HostRestoreGate {
public:
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    void begin()noexcept{std::lock_guard<std::mutex> lock(publication);depth.fetch_add(1);epoch.fetch_add(1);}
    void end()noexcept{std::lock_guard<std::mutex> lock(publication);epoch.fetch_add(1);depth.fetch_sub(1);}
    template<class Reader> bool read(AutomaticHostControls& out,Reader&& reader)const noexcept{
        const auto token=epoch.load();if(depth.load()!=0)return false;
        auto value=reader();std::atomic_thread_fence(std::memory_order_acq_rel);
        if(depth.load()!=0||epoch.load()!=token)return false;
        out=value;return true;
    }
    // Reader runs outside the mutex; commit validates the epoch again while
    // holding it. A restore cannot start between validation and publication.
    template<class Reader,class Consumer> bool dispatch(Reader&& reader,Consumer&& consume) noexcept{
        const auto token=epoch.load();if(depth.load()!=0)return false;
        auto value=reader();std::atomic_thread_fence(std::memory_order_acq_rel);
        std::lock_guard<std::mutex> lock(publication);
        if(depth.load()!=0||epoch.load()!=token)return false;
        consume(value,token);return true;
    }
private:
    std::mutex publication;
    std::atomic<unsigned> depth{0},epoch{0};
};
// One control owner (prepare, then polling worker), one audio owner. No APVTS
// access here. Two equal snapshots debounce; a fourth changed poll submits
// even if a gesture has not stopped. Not sample-accurate or transactional.
class AutomaticEQHostController {
public:
    enum class Status:unsigned { stopped,ready,rejected,unavailable,needsPrepare,busy };
    using Submit=AutomaticEQBridge::Submit;
    using BankStatus=AutomaticEQBridge::BankStatus;
    static_assert(std::atomic<Status>::is_always_lock_free);
    bool prepare(double sr,unsigned ch,const AutomaticHostControls& c) noexcept {
        prepared=false;accepted.store(0,std::memory_order_relaxed);status.store(Status::unavailable,std::memory_order_release);
        FixedEQConfiguration cfg;unsigned d=0;
        if(!decode(c,sr,ch,cfg,d)){status.store(Status::rejected,std::memory_order_release);return false;}
        const unsigned choice=static_cast<unsigned>(c.budgetChoice);
        const unsigned reserve=choice?reservedBudgets[choice]:d;
        if(d>reserve){status.store(Status::needsPrepare,std::memory_order_release);return false;}
        if(!bridge.prepare(sr,ch,reserve,cfg))return false;
        fs=sr;width=ch;preparedChoice=choice;previous=handled=lastAccepted=c;changedPolls=0;handledStatus=Status::ready;prepared=true;
        accepted.store(1,std::memory_order_release);status.store(Status::ready,std::memory_order_release);return true;
    }
    // Debounce history must not span a bulk state restore.
    void resetObservation() noexcept {previous=handled;changedPolls=0;}
    void observe(const AutomaticHostControls& c) noexcept {
        if(!prepared)return;
        if(c==handled){previous=c;changedPolls=0;status.store(handledStatus,std::memory_order_release);return;}
        if(!(c==previous)){previous=c;if(++changedPolls<4)return;}
        changedPolls=0;
        FixedEQConfiguration cfg;unsigned d=0;
        if(!decode(c,fs,width,cfg,d)){finish(c,Status::rejected);return;}
        if(static_cast<unsigned>(c.budgetChoice)!=preparedChoice||d>bridge.latencySamples()){finish(c,Status::needsPrepare);return;}
        // Preserve the last accepted DSP request even after a rejected edit.
        // A no-op is still an accepted control snapshot, not a new DSP bank.
        const auto comparable=withoutDormantEdits(c,lastAccepted,bridge.requestedBank().kind);
        if(sameEffectiveHostRequest(comparable,lastAccepted)){
            lastAccepted=c;accepted.fetch_add(1,std::memory_order_release);finish(c,Status::ready);return;
        }
        if((spectralTimingOnly(comparable,lastAccepted)||spectralMaskOnly(comparable,lastAccepted)||spectralDepthOnly(comparable,lastAccepted))&&bridge.submitSpectralTiming(cfg.spectral,true)){
            lastAccepted=c;accepted.fetch_add(1,std::memory_order_release);finish(c,Status::ready);return;
        }
        if(fixedDynamicControlsOnly(comparable,lastAccepted)&&bridge.submitFixedDynamicControls(cfg.eq)){
            lastAccepted=c;accepted.fetch_add(1,std::memory_order_release);finish(c,Status::ready);return;
        }
        if(fixedStaticGainOnly(comparable,lastAccepted)&&bridge.submitFixedStaticGainControls(cfg.eq)){
            lastAccepted=c;accepted.fetch_add(1,std::memory_order_release);finish(c,Status::ready);return;
        }
        const auto result=bridge.submit(cfg);
        switch(result){
            case Submit::busy:status.store(Status::busy,std::memory_order_release);return; // retry stable snapshot
            case Submit::invalid:finish(c,Status::rejected);return;
            case Submit::needsPrepare:finish(c,Status::needsPrepare);return;
            default:lastAccepted=c;accepted.fetch_add(1,std::memory_order_release);finish(c,Status::ready);return;
        }
    }
    Status getStatus()const noexcept{return status.load(std::memory_order_acquire);}
    unsigned acceptedRevision()const noexcept{return accepted.load(std::memory_order_acquire);}
    BankStatus activeBank()const noexcept{return acceptedRevision()?bridge.activeBank():BankStatus{};}
    BankStatus requestedBank()const noexcept{return acceptedRevision()?bridge.requestedBank():BankStatus{};}
    unsigned latencySamples()const noexcept{return prepared?bridge.latencySamples():0;}
    bool tryReadDisplay(EQDisplaySnapshot& out) noexcept{return bridge.tryReadDisplay(out);}
    void selectSpectralDetail(unsigned slot) noexcept {bridge.selectSpectralDetail(slot);}
    void reset()noexcept{if(prepared)bridge.reset();}
    template<class Reader> bool processFloat(float*const* p,int ch,int n,Reader&& read)noexcept{return prepared&&bridge.processFloat(p,ch,n,read);}
private:
    static bool decode(const AutomaticHostControls& c,double sr,unsigned ch,FixedEQConfiguration& cfg,unsigned& d)noexcept{
        return std::isfinite(c.budgetChoice)&&c.budgetChoice>=0&&c.budgetChoice<reservedBudgets.size()&&std::floor(c.budgetChoice)==c.budgetChoice&&decodeUnifiedHostControls(c.fixed,sr,ch,cfg)&&LiveFixedLatencyEQBridge::requiredLatency(cfg,d);
    }
    void finish(const AutomaticHostControls& c,Status s)noexcept{handled=c;handledStatus=s;status.store(s,std::memory_order_release);}
    AutomaticEQBridge bridge;
    AutomaticHostControls previous,handled,lastAccepted;
    double fs=0;unsigned width=0,preparedChoice=0,changedPolls=0;bool prepared=false;
    Status handledStatus=Status::stopped;
    std::atomic<Status> status{Status::stopped};std::atomic<unsigned> accepted{0};
};
}
