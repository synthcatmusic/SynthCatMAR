#pragma once
#include "VariableShape.h"
namespace synthcat::eq {
// Fuse adjacent correction shelves, retaining factorization near DC/Nyquist.
inline bool fuseShelves(Coeff a,Coeff b,Coeff& out) noexcept {
    if(a.a2!=0.||a.b2!=0.||b.a2!=0.||b.b2!=0.||!stable(a)||!stable(b))return false;
    const auto conditioned=[](double x,double y){return std::min(std::abs(x+y),std::abs(x-y))>.003*(std::abs(x)+std::abs(y));};
    if(!conditioned(1.,a.a1)||!conditioned(1.,b.a1)||!conditioned(a.b0,a.b1)||!conditioned(b.b0,b.b1))return false;
    Coeff c{a.b0*b.b0,a.b0*b.b1+a.b1*b.b0,a.b1*b.b1,a.a1+b.a1,a.a1*b.a1};
    if(!stable(c))return false;
    out=c;return true;
}
inline bool compactBranch(const FractionalCutBranch& in,FractionalCutBranch& out) noexcept {
    if(in.count<14||in.count>in.capacity)return false;
    FractionalCutBranch d;const unsigned start=in.count-in.shelves-1;
    for(unsigned i=0;i<in.count;++i)if(!stable(in.sections[i]))return false;
    for(unsigned i=0;i<start;++i)d.sections[d.count++]=in.sections[i];
    for(unsigned i=start;i<in.count-1;i+=2){Coeff c;if(fuseShelves(in.sections[i],in.sections[i+1],c))d.sections[d.count++]=c;
        else{d.sections[d.count++]=in.sections[i];d.sections[d.count++]=in.sections[i+1];}}
    d.sections[d.count++]=in.sections[in.count-1];out=d;return true;
}
inline bool compactDesign(const ResonantCutDesign& in,ResonantCutDesign& out) noexcept {
    if(!std::isfinite(in.cut.blend)||in.cut.blend<0.||in.cut.blend>=1.)return false;
    auto d=in;
    if(in.cut.blend!=0.&&(!compactBranch(in.cut.lower,d.cut.lower)||!compactBranch(in.cut.upper,d.cut.upper)))return false;
    out=d;return true;
}
class CompactResonantCutSection {
public:
    bool set(const ResonantCutDesign& in) noexcept {ResonantCutDesign d;if(!compactDesign(in,d))return false;return section.set(d);}
    void reset() noexcept {section.reset();}
    double process(double x) noexcept {return section.process(x);}
private: ResonantCutSection section;
};
}
