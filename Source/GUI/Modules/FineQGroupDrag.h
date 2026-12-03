#pragma once
#include "FineQGraphInteraction.h"
namespace synthcat::gui::fineq {
enum class DragAxis { both,frequency,gain,quality };
inline bool hasGain(float shape) noexcept {return shape<=2||shape==7||shape==8;}
// dx/dy are normalized to the graph dimensions, positive right/down.
// A single common clamp retains relative spacing and gain offsets.
inline Result proposeGroupDrag(const State& source,Selection targets,double dx,double dy,DragAxis axis,bool fine,double rate,unsigned channels,State& out,double verticalDb=30.) noexcept {
    if(!VerticalRange::valid(verticalDb)||targets.none()||!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(rate)||rate<8000||rate>384000)return Result::invalid;
    if(axis!=DragAxis::both&&axis!=DragAxis::frequency&&axis!=DragAxis::gain&&axis!=DragAxis::quality)return Result::invalid;
    eq::FixedEQConfiguration cfg;if(!eq::decodeUnifiedHostControls(source,rate,channels,cfg))return Result::invalid;
    const double scale=fine?.2:1.,top=std::clamp(rate*.499,20.,30000.);
    const bool frequency=axis==DragAxis::both||axis==DragAxis::frequency;
    const bool gain=axis==DragAxis::both||axis==DragAxis::gain;
    double fmin=-100.,fmax=100.,gmin=-60.,gmax=60.,qmin=-100.,qmax=100.;
    bool anyGain=false;
    for(unsigned i=0;i<noSlot;++i)if(targets[i]){
        const auto& b=source.base.bands[i];
        if(frequency&&dx!=0.&&b[eq::hz]>top)return Result::unsupported;
        fmin=std::max(fmin,std::log(10./b[eq::hz]));fmax=std::min(fmax,std::log(top/b[eq::hz]));
        if(hasGain(b[eq::shape])){anyGain=true;gmin=std::max(gmin,-30.-b[eq::gain]);gmax=std::min(gmax,30.-b[eq::gain]);}
        qmin=std::max(qmin,std::log(double(eq::hostFields[eq::q].lo)/b[eq::q]));qmax=std::min(qmax,std::log(30./b[eq::q]));
    }
    if(axis==DragAxis::gain&&!anyGain)return Result::unsupported;
    const double f=frequency&&dx!=0.?std::clamp(std::clamp(dx,-2.,2.)*scale*std::log(top/10.),fmin,fmax):0.;
    const double g=gain&&anyGain?std::clamp(-std::clamp(dy,-2.,2.)*scale*2.*verticalDb,gmin,gmax):0.;
    const double q=axis==DragAxis::quality?std::clamp(-std::clamp(dy,-2.,2.)*scale*std::log(16.),qmin,qmax):0.;
    auto next=source;
    for(unsigned i=0;i<noSlot;++i)if(targets[i]){
        auto& b=next.base.bands[i];
        if(f!=0.)b[eq::hz]=float(std::clamp(double(b[eq::hz])*std::exp(f),10.,top));
        if(g!=0.&&hasGain(b[eq::shape]))b[eq::gain]=float(std::clamp(double(b[eq::gain])+g,-30.,30.));
        if(q!=0.)b[eq::q]=float(std::clamp(double(b[eq::q])*std::exp(q),double(eq::hostFields[eq::q].lo),30.));
    }
    if(!eq::decodeUnifiedHostControls(next,rate,channels,cfg))return Result::invalid;
    out=next;return Result::ok;
}
}
