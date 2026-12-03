#pragma once
#include "StaticBiquad.h"

namespace synthcat::eq {
// 8.6a research only: matched pole/zero mapping of proper, equal-degree
// minimum-phase analog prototypes. No resampling, no audio-path delay.
// Design while stopped; Section handles processing. DC gain is normalized.
// Near Nyquist the analog response cannot be matched exactly by a real IIR.
// Unsupported shapes are rejected, not silently mapped to another mode.
inline bool designAnalogMatched(double fs,Settings s,Coeff& out) noexcept {
    Coeff validated;
    if(!design(fs,s,validated))return false;
    if(s.shape!=Shape::bell&&s.shape!=Shape::lowShelf&&s.shape!=Shape::highShelf)return false;
    if(s.gainDb==0.){out={};return true;}
    constexpr double pi=3.1415926535897932384626433832795;
    const double w=2.*pi*effectiveHz(fs,s.hz)/fs,A=std::pow(10.,s.gainDb/40.);
    // Normalized monic analog quadratics s^2 + d*s + c.
    double nd=A/s.q,nc=1.,dd=1./(A*s.q),dc=1.,dcGain=1.;
    if(s.shape!=Shape::bell){
        const double k=std::sqrt((A+1./A)*(1./s.shelfSlope-1.)+2.);
        if(s.shape==Shape::lowShelf){nd=std::sqrt(A)*k;nc=A;dd=k/std::sqrt(A);dc=1./A;dcGain=A*A;}
        else{nd=k/std::sqrt(A);nc=1./A;dd=std::sqrt(A)*k;dc=A;}
    }
    using C=std::complex<double>;
    const auto mapped=[w](double d,double c){
        const C root=std::sqrt(C(d*d-4.*c,0.));
        // Avoid cancellation of the small real pole at low Q.
        const C r1=(-d-root)*.5,r2=c/r1;
        return std::array<C,2>{std::exp(w*r1),std::exp(w*r2)};
    };
    const auto p=mapped(dd,dc),z=mapped(nd,nc);
    const double norm=dcGain*std::real((1.-p[0])*(1.-p[1]))/std::real((1.-z[0])*(1.-z[1]));
    const Coeff result{norm,-norm*std::real(z[0]+z[1]),norm*std::real(z[0]*z[1]),-std::real(p[0]+p[1]),std::real(p[0]*p[1])};
    if(!stable(result)||!stable(Coeff{1.,0.,0.,result.b1/result.b0,result.b2/result.b0}))return false;
    out=result;return true;
}
}
