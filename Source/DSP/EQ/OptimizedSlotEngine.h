#pragma once
#include "StaticSlotEngine.h"
#include "PackedStereoKernel.h"
#include <variant>
#include <cstdint>

namespace synthcat::eq {
// 8.3a: fixed stable slot identities, static configuration only. No locks,
// allocation, coefficient design or host pointer retention in process().
// configure/reset must run with processing stopped, on the owning thread.
class OptimizedSlotEngine {
    using Kernel=std::variant<Section,TiltSection,CutSection,ResonantCutSection>;
    struct Band {
        #if SMT_EQ_PACKED_SSE2
        std::variant<Kernel,PackedStereoKernel> storage{};
        bool packed=false;
#else
        std::array<Kernel,2> lanes{};
#endif
        Placement placement=Placement::stereo;
        bool enabled=false;
        template<class K,class D> bool assign(const D& d) noexcept {
            #if SMT_EQ_PACKED_SSE2
            if(packed){storage.template emplace<PackedStereoKernel>().set(d);return true;}
            if(!storage.template emplace<Kernel>().template emplace<K>().set(d))return false;
#else
            for(auto& lane:lanes)if(!lane.template emplace<K>().set(d))return false;
#endif
            return true;
        }
        bool set(double fs,unsigned channels,const SlotSettings& s) noexcept {
            if(static_cast<unsigned>(s.shape)>9||static_cast<unsigned>(s.placement)>4||
               !std::isfinite(s.hz)||s.hz<10.||s.hz>30000.||!std::isfinite(s.gainDb)||std::abs(s.gainDb)>30.||
               !std::isfinite(s.q)||s.q<.1||s.q>30.||!std::isfinite(s.shelfSlope)||s.shelfSlope<.1||s.shelfSlope>1.||
               !std::isfinite(s.order)||s.order<1.||s.order>16.)return false;
            if(channels==1&&s.enabled&&s.placement!=Placement::stereo&&s.placement!=Placement::left)return false;
            placement=s.placement;enabled=s.enabled;
#if SMT_EQ_PACKED_SSE2
            packed=channels==2&&placement==Placement::stereo;
#endif
            switch(s.shape){
            case SlotShape::bell:case SlotShape::lowShelf:case SlotShape::highShelf:{
                Coeff d; const auto shape=s.shape==SlotShape::bell?Shape::bell:s.shape==SlotShape::lowShelf?Shape::lowShelf:Shape::highShelf;
                if(!design(fs,Settings{shape,s.hz,s.gainDb,s.q,s.shelfSlope},d))return false;
                // A zero-gain EQ must not introduce M/S rounding or consume DSP.
                enabled=enabled&&s.gainDb!=0.;return assign<Section>(d);}
            case SlotShape::tiltShelf:case SlotShape::flatTilt:{
                TiltDesign d;if(!design(fs,TiltSettings{s.shape==SlotShape::tiltShelf?TiltShape::shelf:TiltShape::flat,s.hz,s.gainDb,s.shelfSlope},d))return false;
                enabled=enabled&&s.gainDb!=0.;return assign<TiltSection>(d);}
            case SlotShape::lowCut:case SlotShape::highCut:{
                ResonantCutDesign d;if(!design(fs,ResonantCutSettings{s.shape==SlotShape::lowCut?CutShape::lowCut:CutShape::highCut,s.hz,s.order,s.q},d))return false;
                return assign<ResonantCutSection>(d);}
            case SlotShape::notch:case SlotShape::bandPass:case SlotShape::allPass:{
                if(std::floor(s.order)!=s.order)return false;
                CutDesign d;const auto shape=s.shape==SlotShape::notch?VariableShape::notch:s.shape==SlotShape::bandPass?VariableShape::bandPass:VariableShape::allPass;
                if(!design(fs,VariableShapeSettings{shape,s.hz,s.q,static_cast<unsigned>(s.order)},d))return false;
                return assign<CutSection>(d);}
            }
            return false;
        }
        double run(unsigned i,double x) noexcept {
#if SMT_EQ_PACKED_SSE2
            (void)i;return std::visit([x](auto& k){return k.process(x);},std::get<Kernel>(storage));
#else
            return std::visit([x](auto& k){return k.process(x);},lanes[i]);
#endif
        }
        void reset() noexcept {
#if SMT_EQ_PACKED_SSE2
            if(packed)std::get<PackedStereoKernel>(storage).reset();else std::visit([](auto& k){k.reset();},std::get<Kernel>(storage));
#else
            for(auto& lane:lanes)std::visit([](auto& k){k.reset();},lane);
#endif
        }
        void process(StereoFrame& x,unsigned channels) noexcept {
            if(channels==1){x.left=run(0,x.left);return;}
            switch(placement){
            case Placement::stereo:
#if SMT_EQ_PACKED_SSE2
                std::get<PackedStereoKernel>(storage).process(x.left,x.right);
#else
                x.left=run(0,x.left);x.right=run(1,x.right);
#endif
                break;
            case Placement::left:x.left=run(0,x.left);break;
            case Placement::right:x.right=run(0,x.right);break;
            case Placement::mid:{const double m=.5*x.left+.5*x.right,delta=run(0,m)-m;x.left+=delta;x.right+=delta;break;}
            case Placement::side:{const double s=.5*x.left-.5*x.right,delta=run(0,s)-s;x.left+=delta;x.right-=delta;break;}
            }
            if(!std::isfinite(x.left)||!std::isfinite(x.right)){reset();x={};}
        }
    };
public:
    // All-or-nothing transaction. Slot index is identity, not chain position.
    // All stored settings (including disabled slots) must be valid; inactive
    // shape-specific fields are range checked but not used in the response.
    bool configure(double fs,unsigned channels,const SlotConfiguration& cfg) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||(channels!=1&&channels!=2))return false;
        std::array<bool,slotCount> seen{};
        for(auto id:cfg.order){if(id>=slotCount||seen[id])return false;seen[id]=true;}
        std::array<Band,slotCount> next{};
        std::array<unsigned,slotCount> active{};unsigned count=0;
        for(unsigned id=0;id<slotCount;++id)if(!next[id].set(fs,channels,cfg.slots[id]))return false;
        for(auto id:cfg.order)if(next[id].enabled)active[count++]=id;
        bands=next;activeIds=active;activeCount=count;configuration=cfg;rate=fs;width=channels;return true;
    }
    void reset() noexcept {for(auto& b:bands)b.reset();}
    StereoFrame process(StereoFrame x) noexcept {
        if(rate==0.)return x;
        return processRange(sanitize(x),0,activeCount);
    }
    // Planar in-place doubles; caller must supply nonoverlapping arrays of n samples.
    // Reject null, identical stereo pointers and unprepared engine.
    bool processBlock(double* left,double* right,std::size_t n) noexcept {
        if(rate==0.||!left||(width==2&&(!right||left==right)))return false;
        for(std::size_t i=0;i<n;++i){const auto y=process({left[i],width==2?right[i]:0.});left[i]=y.left;if(width==2)right[i]=y.right;}
        return true;
    }
    // Audio-thread-only partial chain helpers; callers hold exclusive banks.
    StereoFrame sanitize(StereoFrame x) const noexcept {
        if(!std::isfinite(x.left))x.left=0.;
        if(width==1||!std::isfinite(x.right))x.right=0.;
        return x;
    }
    StereoFrame processRange(StereoFrame x,unsigned begin,unsigned end) noexcept {
        for(unsigned i=begin;i<end;++i)bands[activeIds[i]].process(x,width);
        return x;
    }
    unsigned commonPrefix(const OptimizedSlotEngine& other) const noexcept {
        if(rate!=other.rate||width!=other.width)return 0;
        unsigned n=0;
        while(n<activeCount&&n<other.activeCount){
            const auto id=activeIds[n];if(id!=other.activeIds[n])break;
            const auto& a=configuration.slots[id];const auto& b=other.configuration.slots[id];
            if(a.shape!=b.shape||a.placement!=b.placement||a.hz!=b.hz||a.gainDb!=b.gainDb||a.q!=b.q||a.shelfSlope!=b.shelfSlope||a.order!=b.order)break;
            ++n;
        }return n;
    }
    void adoptPrefix(OptimizedSlotEngine& source,unsigned n) noexcept {
        // Bounded state transfer at commit; target exclusively audio-owned.
        for(unsigned i=0;i<n;++i)bands[activeIds[i]]=source.bands[source.activeIds[i]];
    }
    const SlotConfiguration& settings() const noexcept {return configuration;}
    unsigned activeSlots() const noexcept {return activeCount;}
    unsigned channels() const noexcept {return width;}
    double sampleRate() const noexcept {return rate;}
private:
    std::array<Band,slotCount> bands{};
    std::array<unsigned,slotCount> activeIds{};
    SlotConfiguration configuration{};
    unsigned activeCount=0,width=0;double rate=0.;
};
}
