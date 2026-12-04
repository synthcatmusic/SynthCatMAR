#pragma once
#include "EQInspectorModel.h"
#include <bitset>
namespace synthcat::gui::fineq {
// View policy only: manual inspector pages retain access to stored values.
// A contextual row is shown only when its parameter applies to this shape/mode.
using InspectorRows=std::bitset<eq::fieldCount>;
inline InspectorRows contextualInspectorRows(const eq::FixedHostControls& c,unsigned slot,bool selected) noexcept {
    InspectorRows rows;
    if(!selected||slot>=eq::slotCount)return rows;
    const auto& b=c.base.bands[slot];const auto sh=b[eq::shape];
    if(!eq::fieldValid(sh,eq::hostFields[eq::shape])||std::floor(sh)!=sh)return rows;
    const bool spectral=c.nodeModes[slot]!=0.f, dynamic=b[eq::dynamic]!=0.f;
    if(!spectral)rows.set(eq::placement);
    if(sh==1.f||sh==2.f||sh==7.f)rows.set(eq::shelf);
    if(!spectral&&(sh==3.f||sh==4.f||sh==5.f||sh==6.f||sh==9.f))rows.set(eq::order);
    if(spectral){
        for(unsigned f:{eq::source,eq::ratio,eq::attack,eq::release,eq::range})rows.set(f);
    }else{
        // Keep the off switch available even for a rejected legacy setting.
        if(dynamic||(sh<=2.f&&c.base.phase!=2.f))rows.set(eq::dynamic);
        if(dynamic&&sh<=2.f&&c.base.phase!=2.f){
            for(unsigned f:{eq::source,eq::detector,eq::threshold,eq::ratio,eq::knee,eq::attack,eq::release,eq::range,eq::autoThreshold,eq::autoTiming})rows.set(f);
            if(b[eq::detector]==1.f)rows.set(eq::rms);
        }
    }
    return rows;
}
}
