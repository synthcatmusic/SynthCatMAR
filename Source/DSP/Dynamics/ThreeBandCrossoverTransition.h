#pragma once
#include "ThreeBandCrossoverFFT.h"

namespace synthcat::dynamics {
// Two preprepared, continuously warm anchor pairs. Single processing owner.
// This prototype interpolates responses, not cutoff frequency itself.
class ThreeBandCrossoverTransition {
public:
    using Bands=ThreeBandCrossoverFFT::Bands;
    struct Anchor { double lowHz=180.,highHz=2500.; };
    bool prepare(double fs,Anchor a,Anchor b,std::size_t partition=256,double lowBlend=0.,double highBlend=0.) {
        ThreeBandCrossoverTransition next;
        if(!next.first.prepare(fs,a.lowHz,a.highHz,partition)||!next.second.prepare(fs,b.lowHz,b.highHz,partition))return false;
        next.delay.resize(next.latencySamples()+1);
        next.length=static_cast<unsigned>(std::llround(fs*.020));
        if(!next.setTargets(lowBlend,highBlend))return false;
        next.reset();*this=std::move(next);return true;
    }
    std::size_t latencySamples() const noexcept {return first.latencySamples();}
    // Reject a nonfinite pair atomically, clamp finite values, keep state warm.
    bool setTargets(double lowBlend,double highBlend) noexcept {
        if(!length||!std::isfinite(lowBlend)||!std::isfinite(highBlend))return false;
        low.set(std::clamp(lowBlend,0.,1.),length);high.set(std::clamp(highBlend,0.,1.),length);return true;
    }
    void reset() noexcept {
        first.reset();second.reset();std::fill(delay.begin(),delay.end(),0.);position=0;low.snap();high.snap();
    }
    Bands process(float input) noexcept {
        if(!length)return {};
        const auto a=first.process(input),b=second.process(input);
        delay[position]=std::isfinite(input)?static_cast<double>(input):0.;
        position=position+1==delay.size()?0:position+1;
        const double dry=delay[position],l=low.next(),h=high.next();
        // Both endpoints are bit-identical to their fixed engine when BOTH blends match.
        if(l==0.&&h==0.)return a;
        if(l==1.&&h==1.)return b;
        const double lower=blend(a.low,b.low,l),upper=blend(a.low+a.mid,b.low+b.mid,h);
        return {lower,upper-lower,dry-upper};
    }
    bool processBlock(const float* in,Bands* out,std::size_t count) noexcept {
        if(!length||count>2048||(count&&(!in||!out)))return false;
        for(std::size_t i=0;i<count;++i)out[i]=process(in[i]);
        return true;
    }
private:
    static double blend(double a,double b,double t) noexcept {return t==0.?a:t==1.?b:a+(b-a)*t;}
    struct Ramp {
        double value=0.,target=0.,step=0.;unsigned remaining=0;
        void set(double x,unsigned n) noexcept {if(x!=target){target=x;remaining=n;step=(x-value)/n;}}
        void snap() noexcept {value=target;remaining=0;step=0.;}
        double next() noexcept {if(remaining&&--remaining==0)snap();else if(remaining)value+=step;return value;}
    };
    ThreeBandCrossoverFFT first,second;
    std::vector<double> delay;
    std::size_t position=0;
    unsigned length=0;
    Ramp low,high;
};
} // namespace synthcat::dynamics
