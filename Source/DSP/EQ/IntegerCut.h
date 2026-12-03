#pragma once
#include "StaticTilt.h"

namespace synthcat::eq {
// 8.2a: Butterworth cut bank, 6 dB/oct per order, asymptotic analog slope.
// Independent from the resonant 8.1 biquad: Q is fixed by the pole pattern.
enum class CutShape { lowCut, highCut };
struct CutSettings { CutShape shape=CutShape::lowCut; double hz=1000.; unsigned order=2; };
struct CutDesign {
    static constexpr unsigned capacity=8;
    std::array<Coeff,capacity> sections{};
    unsigned count=0;
};
inline bool design(double fs,CutSettings s,CutDesign& out) noexcept {
    if(!std::isfinite(fs)||fs<8000.||fs>384000.||!std::isfinite(s.hz)||s.hz<10.||s.hz>30000.||s.order<1||s.order>16||static_cast<unsigned>(s.shape)>1)return false;
    constexpr double pi=3.1415926535897932384626433832795;
    const double hz=effectiveHz(fs,s.hz), t=std::tan(pi*hz/fs);
    CutDesign d;
    // Real pole first for odd order; conjugate pairs in ascending Q to reduce internal peaks.
    if(s.order%2){
        const double a=1.+t, b=s.shape==CutShape::lowCut?1./a:t/a;
        d.sections[d.count++]={b,s.shape==CutShape::lowCut?-b:b,0.,(t-1.)/a,0.};
    }
    for(unsigned k=s.order/2;k>0;--k){
        const double q=.5/std::sin(pi*(2.*k-1.)/(2.*s.order));
        // Largest Q is assigned last. Prewarped bilinear second-order analog section.
        const double a=1.+t/q+t*t,b=(s.shape==CutShape::lowCut?1.:t*t)/a;
        d.sections[d.count++]={b,(s.shape==CutShape::lowCut?-2.:2.)*b,b,2.*(t*t-1.)/a,(1.-t/q+t*t)/a};
    }
    for(unsigned k=0;k<d.count;++k)if(!stable(d.sections[k]))return false;
    out=d;return true;
}
inline std::complex<double> response(const CutDesign& d,double fs,double hz) noexcept {
    std::complex<double> h=1.;
    for(unsigned k=0;k<d.count;++k)h*=centeredResponse(d.sections[k],fs,hz);
    return h;
}
class CutSection {
public:
    bool set(const CutDesign& d) noexcept {
        if(d.count>d.capacity)return false;
        for(unsigned k=0;k<d.count;++k)if(!stable(d.sections[k]))return false;
        for(unsigned k=0;k<d.count;++k)(void)sections[k].set(d.sections[k]);
        count=d.count;reset();return true;
    }
    void reset() noexcept {for(auto& s:sections)s.reset();}
    double process(double x) noexcept {
        if(!std::isfinite(x))x=0.;
        for(unsigned k=0;k<count;++k)x=sections[k].process(x);
        return x;
    }
private:
    std::array<Section,CutDesign::capacity> sections{};
    unsigned count=0;
};
}
