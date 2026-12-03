#pragma once
#include "FineQBandModel.h"
namespace synthcat::gui::fineq {
// Message-thread selection; inspector focus is not itself a selected graph node.
inline Selection selectNodes(const State& state,Selection current,unsigned anchor,unsigned hit,Action action,const Selection& visible) noexcept {
    current&=visible;
    if(hit>=noSlot||!visible[hit])return current;
    if(action==Action::toggleSelection){current.flip(hit);return current;}
    if(action==Action::rangeSelection&&anchor<noSlot&&visible[anchor]){
        const auto key=[&](unsigned i){return std::pair<float,unsigned>{state.base.bands[i][eq::hz],i};};
        const auto lo=std::min(key(anchor),key(hit)),hi=std::max(key(anchor),key(hit));
        current.reset();for(unsigned i=0;i<noSlot;++i)if(visible[i]&&key(i)>=lo&&key(i)<=hi)current.set(i);return current;
    }
    if(action==Action::select||action==Action::rangeSelection){current.reset();current.set(hit);}return current;
}
inline Selection rectangleSelection(const std::array<Node,eq::slotCount>& nodes,double x0,double y0,double x1,double y1) noexcept {
    Selection result;if(!std::isfinite(x0)||!std::isfinite(y0)||!std::isfinite(x1)||!std::isfinite(y1))return result;
    for(const auto& n:nodes)if(n.slot<noSlot&&n.x>=std::min(x0,x1)&&n.x<=std::max(x0,x1)&&n.y>=std::min(y0,y1)&&n.y<=std::max(y0,y1))result.set(n.slot);
    return result;
}
inline Result proposeWheel(const State& source,Selection targets,double delta,bool fine,Action action,double rate,unsigned channels,State& out) noexcept {
    if(targets.none()||!std::isfinite(delta)||!std::isfinite(rate)||rate<8000||rate>384000)return Result::invalid;
    if(action!=Action::adjustQ&&action!=Action::adjustGain&&action!=Action::adjustRange)return Result::unsupported;
    auto next=source;const double amount=std::clamp(delta,-4.,4.)*(fine?.2:1.);
    for(unsigned i=0;i<noSlot;++i)if(targets[i]){
        auto& b=next.base.bands[i];const auto sh=b[eq::shape];
        if(action==Action::adjustQ){
            // Cut order is quantized to half-order steps; ordinary Q is multiplicative.
            if(sh==3||sh==4){const double step=amount==0?0:std::copysign(std::max(.5,std::round(std::abs(amount)*2.)*.5),amount);b[eq::order]=float(std::clamp(double(b[eq::order])+step,1.,16.));}
            else b[eq::q]=float(std::clamp(double(b[eq::q])*std::exp2(amount/4.),double(eq::hostFields[eq::q].lo),30.));
        }else{
            const unsigned field=action==Action::adjustGain?eq::gain:eq::range;
            if((field==eq::gain&&!(sh<=2||sh==7||sh==8))||(field==eq::range&&((b[eq::dynamic]==0&&source.nodeModes[i]==0.f)||sh>2)))return Result::unsupported;
            b[field]=float(std::clamp(double(b[field])+amount,-30.,field==eq::range&&source.nodeModes[i]!=0.f?0.:30.));
        }
    }
    eq::FixedEQConfiguration cfg;if(!eq::decodeUnifiedHostControls(next,rate,channels,cfg))return Result::invalid;
    out=next;return Result::ok;
}
}
