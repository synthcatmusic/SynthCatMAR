#pragma once
#include "AdaptiveHybridSlotEngine.h"
#include "AnalogAnchoredBiquad.h"
#include <memory>
#include <new>
#include <variant>
namespace synthcat::eq {
// 8.6c experimental global mode. Stopped owner configures, audio owner processes.
// Analog applies ONLY to static Bell and shelves. Other active bands retain
// their minimum-phase algorithm; query effectivePhase() before displaying mode.
// A failed anchored design rejects the entire candidate (never silent fallback).
enum class PhaseMode : unsigned { minimum, analogExperimental };
enum class EffectivePhase : unsigned { inactive, minimum, analogExperimental, minimumUnsupported, minimumDynamic };
struct AnchoredBiquadDesigner {
    static bool make(double fs,Settings s,Coeff& d) noexcept {return designAnalogAnchored(fs,s,d);}
};
using AnalogStaticEngine=StaticSlotEngineT<BlockResonantCutSection,AnchoredBiquadDesigner>;
using AnalogAdaptiveEngine=AdaptiveHybridSlotEngineT<AnalogStaticEngine>;
class PhaseHybridSlotEngine {
    using Min=std::unique_ptr<AdaptiveHybridSlotEngine>;
    using Analog=std::unique_ptr<AnalogAdaptiveEngine>;
    std::variant<Min,Analog> bank{};
    PhaseMode requested=PhaseMode::minimum;
    template<class P> bool prepare(double fs,unsigned ch,const AdaptiveHybridConfiguration& cfg,PhaseMode mode,bool localStaticEdits) noexcept {
        P candidate(new(std::nothrow) typename P::element_type);
        if(!candidate||!candidate->configure(fs,ch,cfg,localStaticEdits))return false;
        bank=std::move(candidate);requested=mode;return true;
    }
public:
    static constexpr unsigned blockCap=AdaptiveHybridSlotEngine::blockCap;
    bool configure(double fs,unsigned ch,const AdaptiveHybridConfiguration& cfg,PhaseMode mode=PhaseMode::minimum,bool localStaticEdits=false) noexcept {
        switch(mode){case PhaseMode::minimum:return prepare<Min>(fs,ch,cfg,mode,localStaticEdits);
        case PhaseMode::analogExperimental:return prepare<Analog>(fs,ch,cfg,mode,false);}
        return false;
    }
    void reset() noexcept {std::visit([](auto& p){if(p)p->reset();},bank);}
    StereoFrame process(StereoFrame x,KeyPair k={}) noexcept {return std::visit([&](auto& p){return p?p->process(x,k):x;},bank);}
    bool processBlock(double* l,double* r,std::size_t n,const KeyPair* keys=nullptr) noexcept {return std::visit([&](auto& p){return p&&p->processBlock(l,r,n,keys);},bank);}
    bool adoptDynamicControls(unsigned id,const AdaptiveRoutedDynamicDetector::PreparedControls& p,double gain,const AdaptiveSettings& a) noexcept {
        return std::visit([&](auto& engine){return engine&&engine->adoptDynamicControls(id,p,gain,a);},bank);
    }
    bool staticGainBusy()const noexcept{return std::visit([](const auto& p){return p&&p->staticGainBusy();},bank);}
    bool adoptStaticGainSlot(unsigned id,const PreparedStaticGainSlot& p) noexcept {
        return std::visit([&](auto& engine){return engine&&engine->adoptStaticGainSlot(id,p);},bank);
    }
    bool geometryBusy()const noexcept {return std::visit([](const auto& p){return p&&p->geometryBusy();},bank);}
    bool adoptPreparedGeometry(unsigned id,const PreparedDynamicGeometry& p) noexcept {
        return std::visit([&](auto& engine){return engine&&engine->adoptPreparedGeometry(id,p);},bank);
    }
    bool setSource(unsigned id,KeySource s) noexcept {return std::visit([&](auto& p){return p&&p->setSource(id,s);},bank);}
    AdaptiveHybridReading reading(unsigned id) const noexcept {return std::visit([&](const auto& p){return p?p->reading(id):AdaptiveHybridReading{};},bank);}
    unsigned channels() const noexcept {return std::visit([](const auto& p){return p?p->channels():0u;},bank);}
    unsigned activeSlots() const noexcept {return std::visit([](const auto& p){return p?p->activeSlots():0u;},bank);}
    unsigned dynamicSlots() const noexcept {return std::visit([](const auto& p){return p?p->dynamicSlots():0u;},bank);}
    double sampleRate() const noexcept {return std::visit([](const auto& p){return p?p->sampleRate():0.;},bank);}
    PhaseMode phaseMode() const noexcept{return requested;}
    // Disabled and neutral static gain bands are inactive, even if eligible.
    EffectivePhase effectivePhase(unsigned id) const noexcept {
        return std::visit([&](const auto& p){
            if(!p||id>=slotCount)return EffectivePhase::inactive;
            const auto& s=p->settings().audio.slots[id];const auto& d=p->settings().dynamics[id];
            const bool eligible=s.shape==SlotShape::bell||s.shape==SlotShape::lowShelf||s.shape==SlotShape::highShelf;
            const bool tilt=s.shape==SlotShape::tiltShelf||s.shape==SlotShape::flatTilt;
            if(!s.enabled||(!d.enabled&&(eligible||tilt)&&s.gainDb==0.))return EffectivePhase::inactive;
            if(requested==PhaseMode::minimum)return EffectivePhase::minimum;
            if(d.enabled)return EffectivePhase::minimumDynamic;
            return eligible?EffectivePhase::analogExperimental:EffectivePhase::minimumUnsupported;
        },bank);
    }
};
}
