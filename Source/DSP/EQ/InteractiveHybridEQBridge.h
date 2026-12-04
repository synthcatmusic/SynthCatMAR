#pragma once
#include "LiveFixedLatencyEQBridge.h"
namespace synthcat::eq {
// Minimum-phase hybrid. Optional local geometry edits reuse the static and
// dynamic band engines. Single control producer / single audio owner; prepare
// and destruction only while quiescent. No host automation registration.
class InteractiveHybridEQBridge {
public:
    enum class Submit {accepted,busy,invalid,structural};
private:
    using Controls=AdaptiveRoutedDynamicDetector::PreparedControls;
    struct Frame {std::array<Controls,slotCount> controls{};std::array<double,slotCount> gain{};
        std::array<AdaptiveSettings,slotCount> adaptive{};
        std::array<PreparedDynamicGeometry,slotCount> geometry{};
        std::array<PreparedStaticGainSlot,slotCount> stationary{};
        std::uint64_t revision=0;};
    static constexpr unsigned count=4,none=count,cap=64;
    std::array<Frame,count> messages{};
    std::array<std::atomic<bool>,count> free{};
    std::atomic<unsigned> pending{none};std::atomic<std::uint64_t> adopted{0};
    std::uint64_t nextRevision=0;
    std::unique_ptr<AdaptiveHybridSlotEngine> engine;
    AdaptiveHybridConfiguration topology{};
    std::array<bool,slotCount> dynamic{},editable{};bool localEdits=false;
    std::array<std::vector<float>,2> padding{};
    std::array<double,cap> l{},r{};std::array<KeyPair,cap> keys{};
    unsigned width=0,budget=0,cursor=0;double rate=0.;
    static float toFloat(double x) noexcept{return std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max()?static_cast<float>(x):0.f;}
    void release(unsigned i) noexcept{free[i].store(true,std::memory_order_release);}
    void poll() noexcept {
        // A complete frame can edit both categories. Never interrupt a local
        // fade; the newest pending frame replaces older queued snapshots.
        if(localEdits&&(engine->geometryBusy()||engine->staticGainBusy()))return;
        const auto i=pending.exchange(none,std::memory_order_acq_rel);if(i==none)return;
        const auto& f=messages[i];for(unsigned j=0;j<slotCount;++j){
            if(dynamic[j]){
                const auto& live=engine->settings().audio.slots[j];const auto& p=f.geometry[j];
                if(localEdits&&(p.slot.hz!=live.hz||p.slot.q!=live.q))engine->adoptPreparedGeometry(j,p);
                else engine->adoptDynamicControls(j,f.controls[j],f.gain[j],f.adaptive[j]);
            }else if(editable[j])engine->adoptStaticGainSlot(j,f.stationary[j]);
        }
        const auto rev=f.revision;release(i);adopted.store(rev,std::memory_order_release);
    }
    static bool validSlot(const SlotSettings& s) noexcept {
        return static_cast<unsigned>(s.shape)<=9&&static_cast<unsigned>(s.placement)<=4&&
            std::isfinite(s.hz)&&s.hz>=10.&&s.hz<=30000.&&std::isfinite(s.gainDb)&&std::abs(s.gainDb)<=30.&&
            std::isfinite(s.q)&&s.q>=.1&&s.q<=30.&&std::isfinite(s.shelfSlope)&&s.shelfSlope>=.1&&s.shelfSlope<=1.&&
            std::isfinite(s.order)&&s.order>=1.&&s.order<=16.;
    }
    static bool sameAdaptive(const AdaptiveSettings& a,const AdaptiveSettings& b) noexcept {
        return a.autoThreshold==b.autoThreshold&&a.autoTiming==b.autoTiming&&a.offsetDb==b.offsetDb&&a.baselineMs==b.baselineMs&&a.gateDb==b.gateDb;
    }
    static bool sameDetector(const DynamicSettings& a,const DynamicSettings& b) noexcept {
        return a.mode==b.mode&&a.placement==b.placement&&a.hz==b.hz&&a.q==b.q&&a.thresholdDb==b.thresholdDb&&a.ratio==b.ratio&&
            a.kneeDb==b.kneeDb&&a.attackMs==b.attackMs&&a.releaseMs==b.releaseMs&&a.rangeDb==b.rangeDb&&a.rmsMs==b.rmsMs&&a.controlFrames==b.controlFrames;
    }
public:
    static_assert(std::atomic<unsigned>::is_always_lock_free&&std::atomic<bool>::is_always_lock_free&&std::atomic<std::uint64_t>::is_always_lock_free);
    bool prepare(double fs,unsigned ch,unsigned reserved,const FixedEQConfiguration& c,bool enableLocalEdits=false) noexcept {
        if(c.mode!=HostEQMode::minimum||c.spectralEnabled||reserved>LiveFixedLatencyEQBridge::maxBudget)return false;
        if(enableLocalEdits)for(unsigned i=0;i<slotCount;++i){const auto& b=c.eq.audio.slots[i];const auto& d=c.eq.dynamics[i];
            if(b.enabled&&d.enabled&&(b.hz!=d.detector.hz||b.q!=d.detector.q))return false;
        }
        try{auto e=std::make_unique<AdaptiveHybridSlotEngine>();if(!e->configure(fs,ch,c.eq,enableLocalEdits))return false;
            std::array<std::vector<float>,2> p;for(unsigned i=0;i<ch;++i)p[i].assign(reserved,0.f);
            engine=std::move(e);padding=std::move(p);topology=c.eq;rate=fs;width=ch;budget=reserved;cursor=0;
            localEdits=enableLocalEdits;
            for(unsigned i=0;i<slotCount;++i){const auto& b=topology.audio.slots[i];
                dynamic[i]=b.enabled&&topology.dynamics[i].enabled;
                editable[i]=localEdits&&b.enabled&&!topology.dynamics[i].enabled&&localStaticGainShape(b.shape);
            }
            pending.store(none,std::memory_order_relaxed);for(auto& x:free)x.store(true,std::memory_order_relaxed);
            nextRevision=1;adopted.store(1,std::memory_order_relaxed);return true;
        }catch(...){return false;}
    }
    Submit submit(const FixedEQConfiguration& c) noexcept {
        if(!engine)return Submit::invalid;
        if(c.mode!=HostEQMode::minimum||c.spectralEnabled||c.eq.audio.order!=topology.audio.order)return Submit::structural;
        Frame f;
        for(unsigned i=0;i<slotCount;++i){const auto& a=topology.audio.slots[i];const auto& b=c.eq.audio.slots[i];
            const auto& d=topology.dynamics[i];const auto& n=c.eq.dynamics[i];
            if(!validSlot(b)||!validDynamicSettings(n.detector)||!validAdaptiveSettings(n.adaptive)||!validKeySource(n.source))return Submit::invalid;
            if(a.enabled!=b.enabled||a.shape!=b.shape||a.placement!=b.placement||a.order!=b.order||d.enabled!=n.enabled)return Submit::structural;
            // Validated dormant values are preserved in the host snapshot, not
            // in the immutable prepared topology. They must not force a rebuild
            // on a later audible edit. Enabling the slot still rebuilds.
            if(localEdits&&!b.enabled)continue;
            if(a.shelfSlope!=b.shelfSlope)return Submit::structural;
            if(!editable[i]&&!(localEdits&&dynamic[i])&&(a.hz!=b.hz||a.q!=b.q))return Submit::structural;
            if(editable[i]){if(!f.stationary[i].prepare(rate,width,b))return Submit::invalid;continue;}
            if(!dynamic[i]){if(a.gainDb!=b.gainDb||(!localEdits&&(!sameDetector(d.detector,n.detector)||!sameAdaptive(d.adaptive,n.adaptive)||d.source!=n.source)))return Submit::structural;continue;}
            auto s=n.detector;s.placement=b.placement;
            if(d.detector.mode!=s.mode||d.detector.controlFrames!=s.controlFrames)return Submit::structural;
            if(localEdits){
                if(s.hz!=b.hz||s.q!=b.q||!f.geometry[i].prepare(rate,width,b,n))return Submit::structural;
            }else if(d.detector.hz!=s.hz||d.detector.q!=s.q)return Submit::structural;
            if(!AdaptiveRoutedDynamicDetector::prepareControls(rate,s,n.source,n.adaptive,f.controls[i]))return Submit::invalid;
            f.gain[i]=b.gainDb;f.adaptive[i]=n.adaptive;
        }
        unsigned i=none;for(unsigned j=0;j<count;++j){bool expected=true;if(free[j].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){i=j;break;}}
        if(i==none)return Submit::busy;
        f.revision=++nextRevision;messages[i]=f;const auto old=pending.exchange(i,std::memory_order_acq_rel);if(old!=none)release(old);return Submit::accepted;
    }
    unsigned latencySamples() const noexcept{return budget;}
    std::uint64_t adoptedRevision() const noexcept{return adopted.load(std::memory_order_acquire);}
    // Audio owner only. Adoption does not imply envelope settling or output arrival.
    AdaptiveHybridReading reading(unsigned id) const noexcept{return engine?engine->reading(id):AdaptiveHybridReading{};}
    void reset() noexcept{if(engine)engine->reset();for(auto& p:padding)std::fill(p.begin(),p.end(),0.f);cursor=0;}
    template<class Reader> bool processFloat(float* const* p,int ch,int n,Reader&& read) noexcept {
        if(!engine||ch!=static_cast<int>(width)||n<0)return false;
        if(!n)return true;
        if(!p||!p[0]||(width==2&&(!p[1]||p[0]==p[1])))return false;
        const bool needsKeys=engine->dynamicSlots()!=0;
        for(int off=0;off<n;){poll();const int k=std::min(n-off,static_cast<int>(cap));
            for(int i=0;i<k;++i){l[i]=p[0][off+i];if(width==2)r[i]=p[1][off+i];if(needsKeys)keys[i]=read(off+i,0u);}
            engine->processBlock(l.data(),width==2?r.data():nullptr,k,needsKeys?keys.data():nullptr);
            for(int i=0;i<k;++i){p[0][off+i]=toFloat(l[i]);if(width==2)p[1][off+i]=toFloat(r[i]);
                if(budget){for(unsigned c=0;c<width;++c)std::swap(p[c][off+i],padding[c][cursor]);if(++cursor==budget)cursor=0;}}
            off+=k;
        }return true;
    }
    bool process(float* const* p,int ch,int n) noexcept{return processFloat(p,ch,n,[](int,unsigned) noexcept{return KeyPair{};});}
};
}
