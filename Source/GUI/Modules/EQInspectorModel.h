#pragma once
#include "../../DSP/EQ/FixedEQHostControls.h"
namespace synthcat::gui {
// UI policy only. The DSP decoder remains the final authority; never repair a
// preset merely by displaying it. Paired limits modify only the edited field.
enum class EQEditScope { band, spectral, engine };
struct EQEditKey { EQEditScope scope; unsigned field; };
inline const eq::FieldSpec* inspectorSpec(EQEditKey k) noexcept {
    switch(k.scope){
        case EQEditScope::band:return k.field<eq::fieldCount?&eq::hostFields[k.field]:nullptr;
        case EQEditScope::spectral:return k.field<eq::spFieldCount?&eq::spFields[k.field]:nullptr;
        case EQEditScope::engine:return k.field<eq::fixedFieldCount?&eq::fixedFields[k.field]:nullptr;
    }return nullptr;
}
inline bool spectralInspectorEditable(unsigned field) noexcept {
    return field==eq::source||field==eq::ratio||field==eq::attack||field==eq::release||field==eq::range||field==eq::shelf;
}
inline bool inspectorValue(const eq::FixedHostControls& c,EQEditKey k,unsigned band,unsigned region,unsigned channels,float requested,float& result) noexcept {
    const auto* s=inspectorSpec(k);
    if(!s||band>=eq::slotCount||region>=eq::slotCount||!std::isfinite(requested)||(channels!=1&&channels!=2))return false;
    auto v=std::clamp(requested,s->lo,s->hi);
    if(s->step>0)v=std::clamp(s->lo+std::round((v-s->lo)/s->step)*s->step,s->lo,s->hi);
    if(k.scope==EQEditScope::band){const auto& b=c.base.bands[band];
        if(c.nodeModes[band]!=0.f){
            if(!spectralInspectorEditable(k.field))return false;
            if(k.field==eq::range)v=std::min(v,0.f);
        }
        if(k.field==eq::dynamic&&v!=0&&(b[eq::shape]>2||c.base.phase==2))return false;
        if(k.field==eq::placement&&channels==1&&v>1)return false;
        if(k.field==eq::order){if(b[eq::shape]==5||b[eq::shape]==6)v=std::clamp(2.f*std::round(v/2.f),2.f,16.f);else if(b[eq::shape]==9)v=std::round(v);}
    }else if(k.scope==EQEditScope::spectral){const auto& b=c.spectral[region];
        if(k.field==eq::spEnabled&&v!=0.f&&b[eq::spEnabled]==0.f){
            unsigned used=0;for(unsigned i=0;i<eq::slotCount;++i){
                if(c.spectral[i][eq::spEnabled]!=0.f)++used;
                if(c.nodeModes[i]!=0.f&&c.base.bands[i][eq::enabled]!=0.f)++used;
            }
            if(used>=eq::slotCount)return false;
        }
        if(k.field==eq::spLow){if(!eq::fieldValid(b[eq::spHigh],eq::spFields[eq::spHigh]))return false;v=std::min(v,b[eq::spHigh]);}
        if(k.field==eq::spHigh){if(!eq::fieldValid(b[eq::spLow],eq::spFields[eq::spLow]))return false;v=std::max(v,b[eq::spLow]);}
        if(k.field==eq::spGuard){if(!eq::fieldValid(b[eq::spRadius],eq::spFields[eq::spRadius]))return false;v=std::min(v,std::floor(b[eq::spRadius])-1.f);}
        if(k.field==eq::spRadius){if(!eq::fieldValid(b[eq::spGuard],eq::spFields[eq::spGuard]))return false;v=std::max(v,std::floor(b[eq::spGuard])+1.f);}
    }
    if(!eq::fieldValid(v,*s))return false;
    result=v;return true;
}
}
