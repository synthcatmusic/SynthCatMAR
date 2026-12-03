#pragma once
#include "FineQViewport.h"
#include <array>
#include <cstddef>
namespace synthcat::gui::fineq {
// Piecewise linear interpolation in log-frequency coordinates. Include exact
// viewport endpoints and zero crossings so filled lobes never self-intersect.
struct CurvePoint {double x=0.,db=0.;};
template<std::size_t N> struct CurveGeometry {
    std::array<CurvePoint,2*N+2> points{};
    std::size_t count=0;
    bool valid=false;
    bool nonzero=false;
};
template<std::size_t N> CurveGeometry<N> visibleCurve(const std::array<float,N>& samples,const Viewport& view) noexcept {
    static_assert(N>=2);
    CurveGeometry<N> out;
    for(float db:samples)if(!std::isfinite(db))return out;
    const auto sample=[&](double x){const double index=std::clamp(x,0.,1.)*(N-1);const auto i=std::min(N-2,static_cast<std::size_t>(index));return double(samples[i])+(index-i)*(double(samples[i+1])-samples[i]);};
    const auto push=[&](double x,double db){
        if(out.count){const auto prev=out.points[out.count-1];if((prev.db<0.&&db>0.)||(prev.db>0.&&db<0.)){
            const double t=prev.db/(prev.db-db);out.points[out.count++]={prev.x+t*(x-prev.x),0.};
        }}
        out.points[out.count++]={x,db};out.nonzero|=std::abs(db)>1.e-6;
    };
    push(0.,sample(view.start()));
    for(std::size_t i=1;i<N-1;++i){const double x=double(i)/(N-1);if(x>view.start()&&x<view.end())push(view.toView(x),samples[i]);}
    push(1.,sample(view.end()));out.valid=true;return out;
}
}
