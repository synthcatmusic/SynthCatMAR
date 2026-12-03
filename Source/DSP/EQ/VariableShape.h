#pragma once
#include "FractionalCut.h"

namespace synthcat::eq {
// Independent static resonance stage. At cutoff its magnitude is q/qRef.
// This leaves the nominal cut slope unchanged, including fractional orders.
inline constexpr double cutReferenceQ=.7071067811865475244;
struct ResonantCutSettings { CutShape shape=CutShape::lowCut; double hz=1000.,order=2.,q=cutReferenceQ; };
struct ResonantCutDesign { FractionalCutDesign cut{}; Coeff resonance{}; bool active=false; };
inline bool design(double fs,ResonantCutSettings s,ResonantCutDesign& out) noexcept {
    if(!std::isfinite(s.q)||s.q<.1||s.q>30.)return false;
    ResonantCutDesign d;
    if(!design(fs,FractionalCutSettings{s.shape,s.hz,s.order},d.cut))return false;
    if(s.q!=cutReferenceQ){
        constexpr double pi=3.1415926535897932384626433832795;
        const double t=std::tan(pi*effectiveHz(fs,s.hz)/fs), t2=t*t;
        const double a=1.+t/s.q+t2;
        d.resonance={(1.+t/cutReferenceQ+t2)/a,2.*(t2-1.)/a,(1.-t/cutReferenceQ+t2)/a,
                     2.*(t2-1.)/a,(1.-t/s.q+t2)/a};
        if(!stable(d.resonance))return false;
        d.active=true;
    }
    out=d;return true;
}
inline std::complex<double> response(const ResonantCutDesign& d,double fs,double hz) noexcept {
    auto h=response(d.cut,fs,hz);return d.active?h*centeredResponse(d.resonance,fs,hz):h;
}
class ResonantCutSection {
public:
    bool set(const ResonantCutDesign& d) noexcept {
        if(d.active&&!stable(d.resonance))return false;
        if(!cut.set(d.cut))return false;
        if(d.active)(void)resonance.set(d.resonance);
        active=d.active;reset();return true;
    }
    void reset() noexcept {cut.reset();resonance.reset();}
    double process(double x) noexcept {const double y=cut.process(x);return active?resonance.process(y):y;}
private: FractionalCutSection cut;Section resonance;bool active=false;
};

// Notch/Band Pass: 1..8 cascaded biquads, preserve total half-power bandwidth
// in the prewarped coordinate. All Pass: reverse Butterworth denominator,
// order 1..16; phase/group delay only. Count is not a dB/oct label for notch/AP.
enum class VariableShape { notch,bandPass,allPass };
struct VariableShapeSettings { VariableShape shape=VariableShape::notch;double hz=1000.,q=cutReferenceQ;unsigned order=2; };
inline bool design(double fs,VariableShapeSettings s,CutDesign& out) noexcept {
    if(!std::isfinite(fs)||fs<8000.||fs>384000.||!std::isfinite(s.hz)||s.hz<10.||s.hz>30000.||!std::isfinite(s.q)||s.q<.1||s.q>30.||s.order<1||s.order>16||static_cast<unsigned>(s.shape)>2)return false;
    CutDesign d;
    if(s.shape==VariableShape::allPass){
        if(!design(fs,CutSettings{CutShape::highCut,s.hz,s.order},d))return false;
        for(unsigned i=0;i<d.count;++i){auto& c=d.sections[i];
            // A2 is exactly zero only for the known real first-order pole.
            if(s.order%2&&i==0){c.b0=c.a1;c.b1=1.;c.b2=0.;}
            else {c.b0=c.a2;c.b1=c.a1;c.b2=1.;}
        }
    }else{
        if(s.order%2)return false;
        d.count=s.order/2;
        if(d.count==1){
            if(!design(fs,Settings{s.shape==VariableShape::notch?Shape::notch:Shape::bandPass,s.hz,0.,s.q,1.},d.sections[0]))return false;
        }else{
            constexpr double pi=3.1415926535897932384626433832795;
            const double factor=std::sqrt(std::expm1(std::log(2.)/d.count));
            const double q=s.shape==VariableShape::notch?s.q/factor:s.q*factor;
            const double w=2.*pi*effectiveHz(fs,s.hz)/fs,alpha=std::sin(w)/(2.*q),a=1.+alpha,b=-2.*std::cos(w)/a;
            const Coeff c=s.shape==VariableShape::notch?Coeff{1./a,b,1./a,b,(1.-alpha)/a}:Coeff{alpha/a,0.,-alpha/a,b,(1.-alpha)/a};
            for(unsigned i=0;i<d.count;++i)d.sections[i]=c;
        }
    }
    for(unsigned i=0;i<d.count;++i)if(!stable(d.sections[i]))return false;
    out=d;return true;
}
}
