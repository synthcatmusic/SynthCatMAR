#pragma once
#include "BlockLiveSlotEngine.h"
#include "DynamicGainFilter.h"
#include "AdaptiveRoutedDynamicDetector.h"

namespace synthcat::eq {
// 8.5b: candidate with per-slot source selection and aligned read-only key frames.
// configure/reset stopped; setSource/process/read on audio owner only.
// No live topology edits, host registration or cross-thread meter reads.
struct AdaptiveSlotDynamics {
    bool enabled=false;
    DynamicSettings detector{};
    KeySource source=KeySource::internal;
    AdaptiveSettings adaptive{};
};
struct AdaptiveHybridConfiguration {
    SlotConfiguration audio{};
    std::array<AdaptiveSlotDynamics,slotCount> dynamics{};
};
struct AdaptiveHybridReading {
    bool active=false;
    DynamicReading detector{};
    AdaptiveReading adaptive{};
    double appliedDb=0.; // last applied total gain, not the detector's requested delta
};
// Complete spare per-band geometry prepared off the audio thread.
struct PreparedDynamicGeometry {
    SlotSettings slot{};AdaptiveSlotDynamics dynamics{};
    DynamicGainFilter filter;AdaptiveRoutedDynamicDetector detector;
    double rate=0.;unsigned channels=0;
    bool prepare(double fs,unsigned ch,const SlotSettings& s,const AdaptiveSlotDynamics& d) noexcept {
        rate=0.;channels=0;
        if(!s.enabled||!d.enabled||d.detector.hz!=s.hz||d.detector.q!=s.q)return false;
        auto ds=d.detector;ds.placement=s.placement;
        if(!filter.prepare(fs,ch,s)||!detector.prepare(fs,ch,ds,d.source,d.adaptive))return false;
        slot=s;dynamics=d;dynamics.detector=ds;rate=fs;channels=ch;return true;
    }
};
template<class StaticEngine=BlockSlotEngine>
class AdaptiveHybridSlotEngineT {
public:
    static constexpr unsigned blockCap=256;
    bool configure(double fs,unsigned channels,const AdaptiveHybridConfiguration& cfg,bool localStaticEdits=false) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||(channels!=1&&channels!=2))return false;
        // Transactional construction on the control/owning thread, stopped.
        AdaptiveHybridSlotEngineT next;
        auto staticCfg=cfg.audio;
        for(unsigned id=0;id<slotCount;++id){
            const auto& s=cfg.audio.slots[id];const auto& d=cfg.dynamics[id];
            if(!validAdaptiveSettings(d.adaptive)||!validDynamicSettings(d.detector)||!validKeySource(d.source))return false;
            if(channels==1&&s.enabled&&s.placement!=Placement::stereo&&s.placement!=Placement::left)return false;
            if(d.enabled&&(s.shape!=SlotShape::bell&&s.shape!=SlotShape::lowShelf&&s.shape!=SlotShape::highShelf))return false;
            if(d.enabled&&s.enabled){
                auto detector=d.detector;detector.placement=s.placement;
                if(!next.filters[id].prepare(fs,channels,s)||!next.detectors[id].prepare(fs,channels,detector,d.source,d.adaptive))return false;
                next.dynamicActive[id]=true;++next.dynamicCount;
                staticCfg.slots[id].enabled=false;
            }
        }
        // Also validates the full slot permutation and every stored static field.
        if(!next.statics.configure(fs,channels,staticCfg,localStaticEdits))return false;
        next.config=cfg;next.width=channels;next.rate=fs;
        next.geometryWarm=static_cast<unsigned>(std::llround(fs*.050));
        next.geometryFade=std::max(1u,static_cast<unsigned>(std::llround(fs*.020)));
        for(auto id:cfg.audio.order)if(next.dynamicActive[id]||next.statics.slotActive(id))next.activeIds[next.activeCount++]=id;
        *this=std::move(next);return true;
    }
    void reset() noexcept {
        statics.reset();for(unsigned id=0;id<slotCount;++id)if(dynamicActive[id]){
            if(transitions[id].remaining)finishGeometry(id);
            detectors[id].reset(config.dynamics[id].source);filters[id].reset();
        }
    }
    StereoFrame process(StereoFrame x,KeyPair keys={}) noexcept {
        if(rate==0.)return x;
        processBlock(&x.left,width==2?&x.right:nullptr,1,&keys);
        if(width==1)x.right=0.;
        return x;
    }
    // In-place non-overlapping planar buffers, no heap allocation or design.
    bool processBlock(double* l,double* r,std::size_t n,const KeyPair* keys=nullptr) noexcept {
        if(rate==0.||!l||(width==2&&(!r||l==r)))return false;
        for(std::size_t off=0;off<n;){
            const unsigned k=static_cast<unsigned>(std::min<std::size_t>(blockCap,n-off));
            auto* left=l+off;auto* right=width==2?r+off:nullptr;
            statics.sanitizePlanar(left,right,k);
            if(dynamicCount==0){statics.processPlanarRange(left,right,k,0,statics.activeSlots());off+=k;continue;}
            // Fixed scratch captures key BEFORE the first band modifies audio.
            std::array<StereoFrame,blockCap> key;
            for(unsigned i=0;i<k;++i)key[i]={left[i],right?right[i]:0.};
            for(unsigned pos=0;pos<activeCount;++pos){const unsigned id=activeIds[pos];
                if(!dynamicActive[id]){statics.processPlanarSlot(left,right,k,id);continue;}
                auto& detector=detectors[id];auto& filter=filters[id];
                for(unsigned i=0;i<k;++i){
                    const auto reading=detector.process(key[i],keys?keys[off+i]:KeyPair{});
                    const StereoFrame input{left[i],right?right[i]:0.};
                    auto y=filter.process(input,reading.gainDb);
                    auto& t=transitions[id];
                    if(t.remaining){
                        const auto next=t.prepared.detector.process(key[i],keys?keys[off+i]:KeyPair{});
                        const auto z=t.prepared.filter.process(input,next.gainDb);
                        const auto elapsed=geometryWarm+geometryFade-t.remaining+1;
                        if(elapsed==geometryWarm+geometryFade)y=z;
                        else if(elapsed>geometryWarm){const double x=double(elapsed-geometryWarm)/geometryFade,w=x*x*(3.-2.*x);
                            y.left+=(z.left-y.left)*w;y.right+=(z.right-y.right)*w;}
                        if(--t.remaining==0)finishGeometry(id);
                    }
                    if(!std::isfinite(y.left)||!std::isfinite(y.right)){filter.reset();y={};}
                    left[i]=y.left;if(right)right[i]=y.right;
                }
            }
            off+=k;
        }return true;
    }
    // Audio owner; the control producer validates the complete snapshot before
    // publication. Geometry, activation and the static cascade stay immutable.
    bool adoptDynamicControls(unsigned id,const AdaptiveRoutedDynamicDetector::PreparedControls& p,
                              double baseGain,const AdaptiveSettings& a) noexcept {
        if(id>=slotCount||!dynamicActive[id]||transitions[id].remaining||!std::isfinite(baseGain)||std::abs(baseGain)>30.||
           !detectors[id].adoptControls(p))return false;
        filters[id].setBaseGain(baseGain);config.audio.slots[id].gainDb=baseGain;
        config.dynamics[id].detector=p.settings;config.dynamics[id].source=p.source;config.dynamics[id].adaptive=a;
        return true;
    }
    bool staticGainBusy()const noexcept{return statics.gainEditBusy();}
    bool adoptStaticGainSlot(unsigned id,const PreparedStaticGainSlot& p) noexcept {
        if(id>=slotCount||dynamicActive[id]||!statics.adoptPreparedGainSlot(id,p))return false;
        config.audio.slots[id]=p.slot;return true;
    }
    // Geometry requests are serialized by the owner; never interrupt a local fade.
    bool geometryBusy()const noexcept {for(const auto& t:transitions)if(t.remaining)return true;return false;}
    bool adoptPreparedGeometry(unsigned id,const PreparedDynamicGeometry& p) noexcept {
        if(id>=slotCount||!dynamicActive[id]||transitions[id].remaining||p.rate!=rate||p.channels!=width||!p.slot.enabled||!p.dynamics.enabled)return false;
        const auto& s=config.audio.slots[id];const auto& d=config.dynamics[id].detector;
        if(s.shape!=p.slot.shape||s.placement!=p.slot.placement||s.shelfSlope!=p.slot.shelfSlope||s.order!=p.slot.order||d.mode!=p.dynamics.detector.mode||d.controlFrames!=p.dynamics.detector.controlFrames)return false;
        transitions[id].prepared=p;transitions[id].remaining=geometryWarm+geometryFade;return true;
    }
    // Audio-owner only. Source changes ramp for 20 ms, even on retarget.
    bool setSource(unsigned id,KeySource source) noexcept {
        if(id>=slotCount||!dynamicActive[id]||transitions[id].remaining||!detectors[id].setSource(source))return false;
        config.dynamics[id].source=source;return true;
    }
    // Audio-owner only. Stable slot IDs, not processing positions.
    AdaptiveHybridReading reading(unsigned id) const noexcept {
        if(id>=slotCount||!dynamicActive[id])return {};
        return {true,detectors[id].getReading(),detectors[id].getAdaptiveReading(),filters[id].appliedGainDb()};
    }
    const AdaptiveHybridConfiguration& settings() const noexcept{return config;}
    unsigned activeSlots() const noexcept{return activeCount;}
    unsigned dynamicSlots() const noexcept{return dynamicCount;}
    unsigned channels() const noexcept{return width;}
    double sampleRate() const noexcept{return rate;}
private:
    struct GeometryTransition {PreparedDynamicGeometry prepared;unsigned remaining=0;};
    std::array<GeometryTransition,slotCount> transitions{};
    unsigned geometryWarm=0,geometryFade=1;
    void finishGeometry(unsigned id) noexcept {
        auto& t=transitions[id];filters[id]=t.prepared.filter;detectors[id]=t.prepared.detector;
        config.audio.slots[id]=t.prepared.slot;config.dynamics[id]=t.prepared.dynamics;t.remaining=0;
    }
    StaticEngine statics{};
    std::array<AdaptiveRoutedDynamicDetector,slotCount> detectors{};
    std::array<DynamicGainFilter,slotCount> filters{};
    AdaptiveHybridConfiguration config{};
    std::array<bool,slotCount> dynamicActive{};
    std::array<unsigned,slotCount> activeIds{};
    unsigned width=0,activeCount=0,dynamicCount=0;double rate=0.;
};
using AdaptiveHybridSlotEngine=AdaptiveHybridSlotEngineT<>;
}
