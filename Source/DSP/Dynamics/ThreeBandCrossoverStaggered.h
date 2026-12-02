#pragma once
#include "ThreeBandCrossoverDistributed.h"

namespace synthcat::dynamics {
// Stereo wrapper: pre-roll one channel by half a partition of zero input.
// This changes only partition phase, not the sample-relative algorithmic delay.
// Quiescent prepare; single processing owner; nonoverlapping valid buffers.
class ThreeBandCrossoverStaggered {
public:
    using Bands=ThreeBandCrossoverReference::Bands;
    using Anchor=ThreeBandCrossoverTransition::Anchor;
    struct Frame { Bands left{},right{}; };
    bool prepare(double fs,Anchor a,Anchor b,std::size_t partition=256,double lowBlend=0.,double highBlend=0.) {
        ThreeBandCrossoverStaggered next;
        if(!next.left.prepare(fs,a,b,partition,lowBlend,highBlend)||
           !next.right.prepare(fs,a,b,partition,lowBlend,highBlend))return false;
        next.phase=partition/2;next.reset();*this=std::move(next);return true;
    }
    void reset() noexcept {
        left.reset();right.reset();
        // reset snaps ramps first. Pre-roll is silent and advances only partition phase.
        for(std::size_t i=0;i<phase;++i)(void)right.process(0.f);
    }
    std::size_t latencySamples() const noexcept {return left.latencySamples();}
    std::size_t partitionSamples() const noexcept {return left.partitionSamples();}
    bool setTargets(double l,double h) noexcept {
        if(!phase||!std::isfinite(l)||!std::isfinite(h))return false;
        return left.setTargets(l,h)&&right.setTargets(l,h);
    }
    Frame process(float l,float r) noexcept {return {left.process(l),right.process(r)};}
    bool processBlock(const float* l,const float* r,Frame* out,std::size_t count) noexcept {
        if(!phase||count>2048||(count&&(!l||!r||!out)))return false;
        for(std::size_t i=0;i<count;++i)out[i]=process(l[i],r[i]);
        return true;
    }
private:
    ThreeBandCrossoverDistributed8 left,right;
    std::size_t phase=0;
};
} // namespace synthcat::dynamics
