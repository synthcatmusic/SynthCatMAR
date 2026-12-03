#pragma once
#include "BlockLiveSlotEngine.h"
#include "DynamicGainFilter.h"

namespace synthcat::eq {
// 8.4c: stopped-configuration, single-owner mixed static/dynamic EQ.
// Local detector tap is the sanitized EQ INPUT (before any EQ band). Each
// detector has its own frequency/Q; its channel placement follows its band.
// No host/external key, live topology edits or cross-thread meter reads yet.
struct SlotDynamics {
    bool enabled=false;
    DynamicSettings detector{};
};
struct HybridConfiguration {
    SlotConfiguration audio{};
    std::array<SlotDynamics,slotCount> dynamics{};
};
struct HybridReading {
    bool active=false;
    DynamicReading detector{};
    double appliedDb=0.; // last applied total gain, not the detector's requested delta
};
class HybridSlotEngine {
public:
    static constexpr unsigned blockCap=256;
    bool configure(double fs,unsigned channels,const HybridConfiguration& cfg) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||(channels!=1&&channels!=2))return false;
        // Transactional construction on the control/owning thread, stopped.
        HybridSlotEngine next;
        auto staticCfg=cfg.audio;
        for(unsigned id=0;id<slotCount;++id){
            const auto& s=cfg.audio.slots[id];const auto& d=cfg.dynamics[id];
            if(!validDynamicSettings(d.detector))return false;
            if(channels==1&&s.enabled&&s.placement!=Placement::stereo&&s.placement!=Placement::left)return false;
            if(d.enabled&&(s.shape!=SlotShape::bell&&s.shape!=SlotShape::lowShelf&&s.shape!=SlotShape::highShelf))return false;
            if(d.enabled&&s.enabled){
                auto detector=d.detector;detector.placement=s.placement;
                if(!next.filters[id].prepare(fs,channels,s)||!next.detectors[id].prepare(fs,channels,detector))return false;
                next.dynamicActive[id]=true;++next.dynamicCount;
                staticCfg.slots[id].enabled=false;
            }
        }
        // Also validates the full slot permutation and every stored static field.
        if(!next.statics.configure(fs,channels,staticCfg))return false;
        next.config=cfg;next.width=channels;next.rate=fs;
        for(auto id:cfg.audio.order)if(next.dynamicActive[id]||next.statics.slotActive(id))next.activeIds[next.activeCount++]=id;
        *this=std::move(next);return true;
    }
    void reset() noexcept {
        statics.reset();for(unsigned id=0;id<slotCount;++id)if(dynamicActive[id]){detectors[id].reset();filters[id].reset();}
    }
    StereoFrame process(StereoFrame x) noexcept {
        if(rate==0.)return x;
        processBlock(&x.left,width==2?&x.right:nullptr,1);
        if(width==1)x.right=0.;
        return x;
    }
    // In-place non-overlapping planar buffers, no heap allocation or design.
    bool processBlock(double* l,double* r,std::size_t n) noexcept {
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
                    const auto reading=detector.process(key[i]);
                    auto y=filter.process({left[i],right?right[i]:0.},reading.gainDb);
                    if(!std::isfinite(y.left)||!std::isfinite(y.right)){filter.reset();y={};}
                    left[i]=y.left;if(right)right[i]=y.right;
                }
            }
            off+=k;
        }return true;
    }
    // Audio-owner only. Stable slot IDs, not processing positions.
    HybridReading reading(unsigned id) const noexcept {
        if(id>=slotCount||!dynamicActive[id])return {};
        return {true,detectors[id].getReading(),filters[id].appliedGainDb()};
    }
    const HybridConfiguration& settings() const noexcept{return config;}
    unsigned activeSlots() const noexcept{return activeCount;}
    unsigned dynamicSlots() const noexcept{return dynamicCount;}
    unsigned channels() const noexcept{return width;}
    double sampleRate() const noexcept{return rate;}
private:
    BlockSlotEngine statics{};
    std::array<DynamicDetector,slotCount> detectors{};
    std::array<DynamicGainFilter,slotCount> filters{};
    HybridConfiguration config{};
    std::array<bool,slotCount> dynamicActive{};
    std::array<unsigned,slotCount> activeIds{};
    unsigned width=0,activeCount=0,dynamicCount=0;double rate=0.;
};
}
