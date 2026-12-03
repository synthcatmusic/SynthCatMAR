#pragma once
#include "BlockLiveSlotEngine.h"
#include "DynamicGainFilter.h"
#include "RoutedDynamicDetector.h"

namespace synthcat::eq {
// 8.5a: candidate with per-slot source selection and aligned read-only key frames.
// configure/reset stopped; setSource/process/read on audio owner only.
// No live topology edits, host registration or cross-thread meter reads.
struct RoutedSlotDynamics {
    bool enabled=false;
    DynamicSettings detector{};
    KeySource source=KeySource::internal;
};
struct RoutedHybridConfiguration {
    SlotConfiguration audio{};
    std::array<RoutedSlotDynamics,slotCount> dynamics{};
};
struct RoutedHybridReading {
    bool active=false;
    DynamicReading detector{};
    double appliedDb=0.; // last applied total gain, not the detector's requested delta
};
class RoutedHybridSlotEngine {
public:
    static constexpr unsigned blockCap=256;
    bool configure(double fs,unsigned channels,const RoutedHybridConfiguration& cfg) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||(channels!=1&&channels!=2))return false;
        // Transactional construction on the control/owning thread, stopped.
        RoutedHybridSlotEngine next;
        auto staticCfg=cfg.audio;
        for(unsigned id=0;id<slotCount;++id){
            const auto& s=cfg.audio.slots[id];const auto& d=cfg.dynamics[id];
            if(!validDynamicSettings(d.detector)||!validKeySource(d.source))return false;
            if(channels==1&&s.enabled&&s.placement!=Placement::stereo&&s.placement!=Placement::left)return false;
            if(d.enabled&&(s.shape!=SlotShape::bell&&s.shape!=SlotShape::lowShelf&&s.shape!=SlotShape::highShelf))return false;
            if(d.enabled&&s.enabled){
                auto detector=d.detector;detector.placement=s.placement;
                if(!next.filters[id].prepare(fs,channels,s)||!next.detectors[id].prepare(fs,channels,detector,d.source))return false;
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
        statics.reset();for(unsigned id=0;id<slotCount;++id)if(dynamicActive[id]){detectors[id].reset(config.dynamics[id].source);filters[id].reset();}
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
                    auto y=filter.process({left[i],right?right[i]:0.},reading.gainDb);
                    if(!std::isfinite(y.left)||!std::isfinite(y.right)){filter.reset();y={};}
                    left[i]=y.left;if(right)right[i]=y.right;
                }
            }
            off+=k;
        }return true;
    }
    // Audio-owner only. Source changes ramp for 20 ms, even on retarget.
    bool setSource(unsigned id,KeySource source) noexcept {
        if(id>=slotCount||!dynamicActive[id]||!detectors[id].setSource(source))return false;
        config.dynamics[id].source=source;return true;
    }
    // Audio-owner only. Stable slot IDs, not processing positions.
    RoutedHybridReading reading(unsigned id) const noexcept {
        if(id>=slotCount||!dynamicActive[id])return {};
        return {true,detectors[id].getReading(),filters[id].appliedGainDb()};
    }
    const RoutedHybridConfiguration& settings() const noexcept{return config;}
    unsigned activeSlots() const noexcept{return activeCount;}
    unsigned dynamicSlots() const noexcept{return dynamicCount;}
    unsigned channels() const noexcept{return width;}
    double sampleRate() const noexcept{return rate;}
private:
    BlockSlotEngine statics{};
    std::array<RoutedDynamicDetector,slotCount> detectors{};
    std::array<DynamicGainFilter,slotCount> filters{};
    RoutedHybridConfiguration config{};
    std::array<bool,slotCount> dynamicActive{};
    std::array<unsigned,slotCount> activeIds{};
    unsigned width=0,activeCount=0,dynamicCount=0;double rate=0.;
};
}
