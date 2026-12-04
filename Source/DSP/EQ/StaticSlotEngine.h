#pragma once
#include "VariableShape.h"
#include <variant>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace synthcat::eq {
// 8.3a: fixed stable slot identities, static configuration only. No locks,
// allocation, coefficient design or host pointer retention in process().
// configure/reset must run with processing stopped, on the owning thread.
enum class SlotShape : std::uint8_t { bell, lowShelf, highShelf, lowCut, highCut, notch, bandPass, tiltShelf, flatTilt, allPass };
enum class Placement : std::uint8_t { stereo, left, right, mid, side };
struct SlotSettings {
    bool enabled=false;
    SlotShape shape=SlotShape::bell;
    Placement placement=Placement::stereo;
    double hz=1000.,gainDb=0.,q=cutReferenceQ,shelfSlope=1.,order=2.;
};
inline constexpr unsigned slotCount=24;
struct SlotConfiguration {
    std::array<SlotSettings,slotCount> slots{};
    std::array<unsigned,slotCount> order=[] {std::array<unsigned,slotCount> a{};for(unsigned i=0;i<slotCount;++i)a[i]=i;return a;}();
};
struct StereoFrame {double left=0.,right=0.;};
// Only enabled minimum-phase Bell/shelf slots support local gain/geometry edits.
inline bool localStaticGainShape(SlotShape shape) noexcept {
    return shape==SlotShape::bell||shape==SlotShape::lowShelf||shape==SlotShape::highShelf;
}
struct PreparedStaticGainSlot {
    SlotSettings slot{};std::array<Section,2> lanes{};
    double rate=0.;unsigned channels=0;
    bool prepare(double fs,unsigned ch,const SlotSettings& s) noexcept {
        rate=0.;channels=0;
        if(!s.enabled||!localStaticGainShape(s.shape)||(ch!=1&&ch!=2)||static_cast<unsigned>(s.placement)>4||
           (ch==1&&s.placement!=Placement::stereo&&s.placement!=Placement::left)||
           !std::isfinite(s.order)||s.order<1.||s.order>16.)return false;
        Coeff c;if(!design(fs,{static_cast<Shape>(s.shape),s.hz,s.gainDb,s.q,s.shelfSlope},c))return false;
        for(auto& lane:lanes)if(!lane.set(c))return false;
        slot=s;rate=fs;channels=ch;return true;
    }
    void process(StereoFrame& x) noexcept {
        if(slot.gainDb==0.)return;
        if(channels==1){x.left=lanes[0].process(x.left);return;}
        switch(slot.placement){
            case Placement::stereo:x.left=lanes[0].process(x.left);x.right=lanes[1].process(x.right);break;
            case Placement::left:x.left=lanes[0].process(x.left);break;
            case Placement::right:x.right=lanes[0].process(x.right);break;
            case Placement::mid:{const double m=.5*x.left+.5*x.right,d=lanes[0].process(m)-m;x.left+=d;x.right+=d;break;}
            case Placement::side:{const double v=.5*x.left-.5*x.right,d=lanes[0].process(v)-v;x.left+=d;x.right-=d;break;}
        }
        if(!std::isfinite(x.left)||!std::isfinite(x.right)){for(auto& lane:lanes)lane.reset();x={};}
    }
};
struct MinimumBiquadDesigner {
    static bool make(double fs,Settings s,Coeff& d) noexcept {return design(fs,s,d);}
};
template<class ResonantKernel=ResonantCutSection,class BiquadDesigner=MinimumBiquadDesigner>
class StaticSlotEngineT {
    template<class T,class=void> struct HasBlock:std::false_type{};
    template<class T> struct HasBlock<T,std::void_t<decltype(std::declval<T&>().processBlock(static_cast<double*>(nullptr),0u)),decltype(std::declval<T&>().processStereoBlock(std::declval<T&>(),static_cast<double*>(nullptr),static_cast<double*>(nullptr),0u))>>:std::true_type{};
    using Kernel=std::variant<Section,TiltSection,CutSection,ResonantKernel>;
    struct Band {
        std::array<Kernel,2> lanes{};
        Placement placement=Placement::stereo;
        bool enabled=false;
        template<class K,class D> bool assign(const D& d) noexcept {
            for(auto& lane:lanes)if(!lane.template emplace<K>().set(d))return false;
            return true;
        }
        bool set(double fs,unsigned channels,const SlotSettings& s) noexcept {
            if(static_cast<unsigned>(s.shape)>9||static_cast<unsigned>(s.placement)>4||
               !std::isfinite(s.hz)||s.hz<10.||s.hz>30000.||!std::isfinite(s.gainDb)||std::abs(s.gainDb)>30.||
               !std::isfinite(s.q)||s.q<.1||s.q>30.||!std::isfinite(s.shelfSlope)||s.shelfSlope<.1||s.shelfSlope>1.||
               !std::isfinite(s.order)||s.order<1.||s.order>16.)return false;
            if(channels==1&&s.enabled&&s.placement!=Placement::stereo&&s.placement!=Placement::left)return false;
            placement=s.placement;enabled=s.enabled;
            switch(s.shape){
            case SlotShape::bell:case SlotShape::lowShelf:case SlotShape::highShelf:{
                Coeff d; const auto shape=s.shape==SlotShape::bell?Shape::bell:s.shape==SlotShape::lowShelf?Shape::lowShelf:Shape::highShelf;
                const Settings spec{shape,s.hz,s.gainDb,s.q,s.shelfSlope};
                if(!(s.enabled?BiquadDesigner::make(fs,spec,d):design(fs,spec,d)))return false;
                // A zero-gain EQ must not introduce M/S rounding or consume DSP.
                enabled=enabled&&s.gainDb!=0.;return assign<Section>(d);}
            case SlotShape::tiltShelf:case SlotShape::flatTilt:{
                TiltDesign d;if(!design(fs,TiltSettings{s.shape==SlotShape::tiltShelf?TiltShape::shelf:TiltShape::flat,s.hz,s.gainDb,s.shelfSlope},d))return false;
                enabled=enabled&&s.gainDb!=0.;return assign<TiltSection>(d);}
            case SlotShape::lowCut:case SlotShape::highCut:{
                ResonantCutDesign d;if(!design(fs,ResonantCutSettings{s.shape==SlotShape::lowCut?CutShape::lowCut:CutShape::highCut,s.hz,s.order,s.q},d))return false;
                return assign<ResonantKernel>(d);}
            case SlotShape::notch:case SlotShape::bandPass:case SlotShape::allPass:{
                if(std::floor(s.order)!=s.order)return false;
                CutDesign d;const auto shape=s.shape==SlotShape::notch?VariableShape::notch:s.shape==SlotShape::bandPass?VariableShape::bandPass:VariableShape::allPass;
                if(!design(fs,VariableShapeSettings{shape,s.hz,s.q,static_cast<unsigned>(s.order)},d))return false;
                return assign<CutSection>(d);}
            }
            return false;
        }
        double run(unsigned i,double x) noexcept {return std::visit([x](auto& k){return k.process(x);},lanes[i]);}
        void reset() noexcept {for(auto& lane:lanes)std::visit([](auto& k){k.reset();},lane);}
        void process(StereoFrame& x,unsigned channels) noexcept {
            if(channels==1){x.left=run(0,x.left);return;}
            switch(placement){
            case Placement::stereo:x.left=run(0,x.left);x.right=run(1,x.right);break;
            case Placement::left:x.left=run(0,x.left);break;
            case Placement::right:x.right=run(0,x.right);break;
            case Placement::mid:{const double m=.5*x.left+.5*x.right,delta=run(0,m)-m;x.left+=delta;x.right+=delta;break;}
            case Placement::side:{const double s=.5*x.left-.5*x.right,delta=run(0,s)-s;x.left+=delta;x.right-=delta;break;}
            }
            if(!std::isfinite(x.left)||!std::isfinite(x.right)){reset();x={};}
        }
        void processPlanar(double* l,double* r,unsigned n,unsigned channels) noexcept {
            // Only the opt-in resonant kernel has section-major block processing.
            if constexpr (!std::is_same_v<ResonantKernel,ResonantCutSection>) {
                if constexpr (HasBlock<ResonantKernel>::value) {
                    if (auto* a=std::get_if<ResonantKernel>(&lanes[0])) {
                        if(channels==1||placement==Placement::left){a->processBlock(l,n);return;}
                        if(placement==Placement::right){a->processBlock(r,n);return;}
                        if(placement==Placement::stereo){a->processStereoBlock(std::get<ResonantKernel>(lanes[1]),l,r,n);return;}
                    }
                }
            }
            for(unsigned i=0;i<n;++i){StereoFrame x{l[i],channels==2?r[i]:0.};process(x,channels);l[i]=x.left;if(channels==2)r[i]=x.right;}
        }
    };
public:
    // All-or-nothing transaction. Slot index is identity, not chain position.
    // All stored settings (including disabled slots) must be valid; inactive
    // shape-specific fields are range checked but not used in the response.
    bool configure(double fs,unsigned channels,const SlotConfiguration& cfg,bool localGainEdits=false) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||(channels!=1&&channels!=2))return false;
        std::array<bool,slotCount> seen{};
        for(auto id:cfg.order){if(id>=slotCount||seen[id])return false;seen[id]=true;}
        std::array<Band,slotCount> next{};
        std::array<unsigned,slotCount> active{};unsigned count=0;
        for(unsigned id=0;id<slotCount;++id)if(!next[id].set(fs,channels,cfg.slots[id]))return false;
        localGainEdits=localGainEdits&&std::is_same_v<BiquadDesigner,MinimumBiquadDesigner>;
        for(auto id:cfg.order)if(next[id].enabled||(localGainEdits&&cfg.slots[id].enabled&&localStaticGainShape(cfg.slots[id].shape)))active[count++]=id;
        bands=next;activeIds=active;activeCount=count;configuration=cfg;rate=fs;width=channels;
        editableGain=localGainEdits;transitions={};warm=static_cast<unsigned>(std::llround(fs*.050));
        fade=std::max(1u,static_cast<unsigned>(std::llround(fs*.020)));return true;
    }
    void reset() noexcept {for(unsigned i=0;i<slotCount;++i){if(transitions[i].remaining)finishGainEdit(i);bands[i].reset();}}
    bool gainEditBusy()const noexcept {for(const auto& t:transitions)if(t.remaining)return true;return false;}
    bool adoptPreparedGainSlot(unsigned id,const PreparedStaticGainSlot& p) noexcept {
        if(!editableGain||id>=slotCount||transitions[id].remaining||p.rate!=rate||p.channels!=width||!p.slot.enabled)return false;
        const auto& a=configuration.slots[id];const auto& b=p.slot;
        if(!a.enabled||!localStaticGainShape(a.shape)||a.shape!=b.shape||a.placement!=b.placement||a.shelfSlope!=b.shelfSlope||a.order!=b.order)return false;
        if(a.hz==b.hz&&a.q==b.q&&a.gainDb==b.gainDb)return true;
        if(a.gainDb==0.&&b.gainDb==0.){configuration.slots[id]=b;return true;}
        const unsigned preRoll=b.gainDb==0.?0u:warm;
        transitions[id]={p,preRoll+fade,preRoll};return true;
    }
    StereoFrame process(StereoFrame x) noexcept {
        if(rate==0.)return x;
        if(!std::isfinite(x.left))x.left=0.;
        if(width==1||!std::isfinite(x.right))x.right=0.;
        for(unsigned i=0;i<activeCount;++i)processGainSlot(activeIds[i],x);
        return x;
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
        for(unsigned i=begin;i<end;++i)processGainSlot(activeIds[i],x);
        return x;
    }
    void sanitizePlanar(double* l,double* r,unsigned n) const noexcept {
        for(unsigned i=0;i<n;++i){if(!std::isfinite(l[i]))l[i]=0.;if(width==2&&!std::isfinite(r[i]))r[i]=0.;}
    }
    void processPlanarRange(double* l,double* r,unsigned n,unsigned begin,unsigned end) noexcept {
        for(unsigned i=begin;i<end;++i)processPlanarSlot(l,r,n,activeIds[i]);
    }
    // Stable-ID helpers for the staged live engine. Both banks audio-owned.
    bool slotActive(unsigned id) const noexcept {return bands[id].enabled||(editableGain&&configuration.slots[id].enabled&&localStaticGainShape(configuration.slots[id].shape));}
    void processPlanarSlot(double* l,double* r,unsigned n,unsigned id) noexcept {
        if(!transitions[id].remaining){if(bands[id].enabled)bands[id].processPlanar(l,r,n,width);return;}
        for(unsigned i=0;i<n;++i){StereoFrame x{l[i],width==2?r[i]:0.};processGainSlot(id,x);l[i]=x.left;if(width==2)r[i]=x.right;}
    }
    void adoptSlot(const StaticSlotEngineT& source,unsigned id) noexcept {
        bands[id]=source.bands[id];
    }
    unsigned commonPrefix(const StaticSlotEngineT& other) const noexcept {
        if(rate!=other.rate||width!=other.width)return 0;
        unsigned n=0;
        while(n<activeCount&&n<other.activeCount){
            const auto id=activeIds[n];if(id!=other.activeIds[n])break;
            const auto& a=configuration.slots[id];const auto& b=other.configuration.slots[id];
            if(a.shape!=b.shape||a.placement!=b.placement||a.hz!=b.hz||a.gainDb!=b.gainDb||a.q!=b.q||a.shelfSlope!=b.shelfSlope||a.order!=b.order)break;
            ++n;
        }return n;
    }
    void adoptPrefix(StaticSlotEngineT& source,unsigned n) noexcept {
        // Bounded state transfer at commit; target exclusively audio-owned.
        for(unsigned i=0;i<n;++i)bands[activeIds[i]]=source.bands[source.activeIds[i]];
    }
    const SlotConfiguration& settings() const noexcept {return configuration;}
    unsigned activeSlots() const noexcept {return activeCount;}
    unsigned channels() const noexcept {return width;}
    double sampleRate() const noexcept {return rate;}
private:
    struct GainTransition {PreparedStaticGainSlot prepared;unsigned remaining=0,preRoll=0;};
    std::array<GainTransition,slotCount> transitions{};
    bool editableGain=false;unsigned warm=0,fade=1;
    void finishGainEdit(unsigned id) noexcept {
        auto& t=transitions[id];auto& b=bands[id];
        for(unsigned c=0;c<2;++c)b.lanes[c].template emplace<Section>(t.prepared.lanes[c]);
        b.enabled=t.prepared.slot.gainDb!=0.;b.placement=t.prepared.slot.placement;
        configuration.slots[id]=t.prepared.slot;t.remaining=0;
    }
    void processGainSlot(unsigned id,StereoFrame& x) noexcept {
        auto& t=transitions[id];const auto input=x;
        if(bands[id].enabled)bands[id].process(x,width);
        if(!t.remaining)return;
        auto y=input;t.prepared.process(y);const unsigned elapsed=t.preRoll+fade-t.remaining+1;
        if(elapsed==t.preRoll+fade)x=y;
        else if(elapsed>t.preRoll){const double a=double(elapsed-t.preRoll)/fade,w=a*a*(3.-2.*a);x.left+=(y.left-x.left)*w;x.right+=(y.right-x.right)*w;}
        if(--t.remaining==0)finishGainEdit(id);
    }
    std::array<Band,slotCount> bands{};
    std::array<unsigned,slotCount> activeIds{};
    SlotConfiguration configuration{};
    unsigned activeCount=0,width=0;double rate=0.;
};
using StaticSlotEngine=StaticSlotEngineT<>;
}
