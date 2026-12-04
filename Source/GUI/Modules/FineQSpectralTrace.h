#pragma once
#include "EQGraphModel.h"
#include "FineQViewport.h"
namespace synthcat::gui::fineq {
// Detail trace is a frozen single-node cut on the base response, not the
// complete time-varying EQ transfer. Retain every visible FFT bin, with
// interpolation in Hz only at the two viewport edges.
template<std::size_t N,std::size_t M,class Visitor>
bool visitSpectralTrace(const std::array<float,N>& cuts,unsigned bins,double fs,
                        const std::array<float,M>& base,const Viewport& view,Visitor&& visit) {
    static_assert(M>=2);
    if(bins<2||bins>N||!std::isfinite(fs)||fs<8000.||fs>384000.)return false;
    for(unsigned k=0;k<bins;++k)if(!std::isfinite(cuts[k])||cuts[k]<0.f)return false;
    for(float db:base)if(!std::isfinite(db))return false;
    const EQGraphScale scale(fs);const double binHz=fs/(2.*(bins-1));
    const double lo=scale.frequency(view.start()),hi=scale.frequency(view.end());
    const auto at=[&](double hz,double x,double cut){
        const double index=scale.x(hz)*(M-1);const auto i=std::min(M-2,static_cast<std::size_t>(index));
        const double db=double(base[i])+(index-i)*(double(base[i+1])-base[i]);
        visit(x,db,db-cut);
    };
    const auto edge=[&](double hz,double x){
        const double k=std::clamp(hz/binHz,0.,double(bins-1));const auto i=std::min(bins-2,static_cast<unsigned>(k));
        at(hz,x,double(cuts[i])+(k-i)*(double(cuts[i+1])-cuts[i]));
    };
    edge(lo,0.);
    for(unsigned k=1;k<bins;++k){const double hz=k*binHz;if(hz<=lo)continue;if(hz>=hi)break;at(hz,std::clamp(view.toView(scale.x(hz)),0.,1.),cuts[k]);}
    edge(hi,1.);return true;
}
}
