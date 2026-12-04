#pragma once
#include "FineQBandModel.h"
namespace synthcat::gui::fineq {
// Relative pointer displacement, not the absolute spectrum dBFS ordinate.
inline bool spectrumDragGain(double dy,double height,double range,double& gain) noexcept {
    if(!std::isfinite(dy)||!std::isfinite(height)||height<=0.||!VerticalRange::valid(range))return false;
    gain=std::round(std::clamp(-dy/height,-.5,.5)*2.*range*10.)/10.;
    return true;
}
inline Result proposeGrabBell(const State& source,double x,double gain,double rate,unsigned channels,Edit& out,const eq::HostControls& defaults=eq::HostControls{}) noexcept {
    out.valid=false;
    if(!std::isfinite(gain)||gain< -30.||gain>30.)return Result::invalid;
    Edit next;
    const auto result=proposeCreate(source,{},Mode::stationary,x,.5,rate,channels,next,defaults);
    if(result!=Result::ok)return result;
    auto& band=next.after.base.bands[next.slot];
    band[eq::shape]=0.f;band[eq::gain]=static_cast<float>(std::round(gain*10.)/10.);
    const auto validated=validateEdit(next.after,rate,channels);
    if(validated!=Result::ok)return validated;
    out=next;return Result::ok;
}
}
