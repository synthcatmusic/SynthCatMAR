#pragma once
#include "IntegerCut.h"

namespace synthcat::eq {
// Research approximation to fractional Butterworth magnitude, over a finite
// prewarped frequency interval. Two causal adjacent-order banks, each corrected
// by shelves and a cutoff-calibrating bell; blend their audio, not their dB.
// Static coefficients only. Integer orders use the original bank exactly.
struct FractionalCutSettings { CutShape shape=CutShape::lowCut; double hz=1000., order=1.5; };
struct FractionalCutBranch {
    static constexpr unsigned shelves=12, capacity=CutDesign::capacity+shelves+1;
    std::array<Coeff,capacity> sections{};
    unsigned count=0;
};
struct FractionalCutDesign {
    FractionalCutBranch lower{},upper{};
    double blend=0.;
};
inline std::complex<double> response(const FractionalCutBranch& d,double fs,double hz) noexcept {
    std::complex<double> h=1.;
    for(unsigned i=0;i<d.count;++i)h*=centeredResponse(d.sections[i],fs,hz);
    return h;
}
inline std::complex<double> response(const FractionalCutDesign& d,double fs,double hz) noexcept {
    const auto lo=response(d.lower,fs,hz);
    if(d.blend==0.)return lo;
    return (1.-d.blend)*lo+d.blend*response(d.upper,fs,hz);
}
inline bool designFractionalBranch(double fs,CutShape shape,double hz,unsigned order,double delta,FractionalCutBranch& out) noexcept {
    CutDesign base;
    if(!design(fs,CutSettings{shape,hz,order},base))return false;
    FractionalCutBranch d;
    for(unsigned i=0;i<base.count;++i)d.sections[d.count++]=base.sections[i];
    if(delta==0.){out=d;return true;}
    constexpr double pi=3.1415926535897932384626433832795;
    const double fc=effectiveHz(fs,hz), t=std::tan(pi*fc/fs), g=std::exp2(-delta), root=std::sqrt(g);
    double correctionDb=0.;
    for(unsigned k=0;k<d.shelves;++k){
        const double center=std::exp2(k+.5), p=center*root,z=center/root;
        // H(s)=(1+s/z)/(1+s/p), s normalized to cutoff. Low cut uses 1/s.
        const double a=shape==CutShape::highCut?t+1./p:1.+t/p;
        const Coeff c=shape==CutShape::highCut?Coeff{(t+1./z)/a,(t-1./z)/a,0.,(t-1./p)/a,0.}
            :Coeff{(1.+t/z)/a,(-1.+t/z)/a,0.,(-1.+t/p)/a,0.};
        if(!stable(c))return false;
        d.sections[d.count++]=c;
        correctionDb-=10./std::log(10.)*(std::log1p(1./(z*z))-std::log1p(1./(p*p)));
    }
    const double q=.56+.85*(1.-1./std::sqrt(static_cast<double>(order)));
    Coeff bell;
    if(!design(fs,Settings{Shape::bell,fc,correctionDb,q,1.},bell))return false;
    d.sections[d.count++]=bell;out=d;return true;
}
inline bool design(double fs,FractionalCutSettings s,FractionalCutDesign& out) noexcept {
    if(!std::isfinite(fs)||fs<8000.||fs>384000.||!std::isfinite(s.hz)||s.hz<10.||s.hz>30000.||!std::isfinite(s.order)||s.order<1.||s.order>16.||static_cast<unsigned>(s.shape)>1)return false;
    FractionalCutDesign d;
    const unsigned n=static_cast<unsigned>(std::floor(s.order));
    d.blend=s.order-n;
    if(!designFractionalBranch(fs,s.shape,s.hz,n,d.blend,d.lower))return false;
    if(d.blend!=0.&&!designFractionalBranch(fs,s.shape,s.hz,n+1,d.blend-1.,d.upper))return false;
    out=d;return true;
}
class FractionalCutSection {
    struct Bank {
        std::array<Section,FractionalCutBranch::capacity> sections{};
        unsigned count=0;
        void set(const FractionalCutBranch& d) noexcept {count=d.count;for(unsigned i=0;i<count;++i)(void)sections[i].set(d.sections[i]);reset();}
        void reset() noexcept {for(auto& s:sections)s.reset();}
        double process(double x) noexcept {for(unsigned i=0;i<count;++i)x=sections[i].process(x);return x;}
    };
public:
    bool set(const FractionalCutDesign& d) noexcept {
        if(!std::isfinite(d.blend)||d.blend<0.||d.blend>=1.||d.lower.count==0||d.lower.count>d.lower.capacity||d.upper.count>d.upper.capacity||(d.blend!=0.&&d.upper.count==0))return false;
        for(const auto* bank:{&d.lower,&d.upper})for(unsigned i=0;i<bank->count;++i)if(!stable(bank->sections[i]))return false;
        lo.set(d.lower);hi.set(d.upper);blend=d.blend;return true;
    }
    void reset() noexcept {lo.reset();hi.reset();}
    double process(double x) noexcept {
        if(!std::isfinite(x))x=0.;
        const double a=lo.process(x);
        if(blend==0.)return a;
        const double y=(1.-blend)*a+blend*hi.process(x);
        if(!std::isfinite(y)){reset();return 0.;}return y;
    }
private:
    Bank lo{},hi{};double blend=0.;
};
}
