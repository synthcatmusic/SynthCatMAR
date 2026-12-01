#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::dynamics {
// Experimental LR4 crossover, causal, zero algorithmic sample delay.
// Fixed-rate, single processing owner. Not a phase-linear or dry-null mode.
class ThreeBandCrossoverMinimumPhase {
public:
    struct Bands { double low=0., mid=0., high=0.; };
    struct Stereo { Bands left,right; };
    bool prepare(double fs,double low=180.,double high=2500.) noexcept {
        if(!std::isfinite(fs)||fs<44100.||fs>192000.||!valid(low,high)) return false;
        rate=fs; ramp=static_cast<unsigned>(std::llround(fs*.020));
        lower=Ramp{};upper=Ramp{};lastLow=lastHigh=0.;setTargets(low,high);reset();return true;
    }
    bool setTargets(double low,double high) noexcept {
        if(rate==0.||!valid(low,high))return false;
        constexpr double pi=3.14159265358979323846;
        if(low!=lastLow){lower.set(std::tan(pi*low/rate),ramp);lastLow=low;}
        if(high!=lastHigh){upper.set(std::tan(pi*high/rate),ramp);lastHigh=high;}return true;
    }
    void reset() noexcept { channels={};lower.snap();upper.snap(); }
    static constexpr unsigned latencySamples() noexcept {return 0;}
    Stereo process(float l,float r) noexcept {
        if(rate==0.)return {};
        const Coeff lo(lower.next()),hi(upper.next());
        return {channels[0].process(std::isfinite(l)?l:0.,lo,hi),channels[1].process(std::isfinite(r)?r:0.,lo,hi)};
    }
private:
    static bool valid(double l,double h) noexcept {return std::isfinite(l)&&std::isfinite(h)&&l>=150.&&l<=800.&&h>=1500.&&h<=8000.;}
    struct Ramp {
        double value=0.,target=0.,step=0.;unsigned remain=0;
        void set(double x,unsigned n) noexcept {if(x!=target){target=x;remain=n;step=(x-value)/n;}}
        void snap() noexcept {value=target;remain=0;step=0.;}
        double next() noexcept {if(remain){if(--remain==0)snap();else value+=step;}return value;}
    };
    struct Coeff {
        static constexpr double k=1.4142135623730950488;
        double a,b,c;
        explicit Coeff(double g) noexcept:a(1./(1.+g*(g+k))),b(g*a),c(g*b){}
    };
    struct Pair {double low,high;};
    struct Svf {
        double s1=0.,s2=0.;
        Pair process(double x,const Coeff& q) noexcept {
            const double v3=x-s2,v1=q.a*s1+q.b*v3,v2=s2+q.b*s1+q.c*v3;
            s1=2.*v1-s1;s2=2.*v2-s2;
            // Avoid denormal tails; far below any representable audio float signal.
            if(std::abs(s1)<1e-100)s1=0.;
            if(std::abs(s2)<1e-100)s2=0.;
            return {v2,x-Coeff::k*v1-v2};
        }
    };
    struct Split {
        Svf first,lp,hp;
        Pair process(double x,const Coeff& q) noexcept {const auto a=first.process(x,q);return {lp.process(a.low,q).low,hp.process(a.high,q).high};}
    };
    struct Channel {
        Split lower,upperLow,upperHigh;
        Bands process(double x,const Coeff& lo,const Coeff& hi) noexcept {
            const auto a=lower.process(x,lo),b=upperLow.process(a.low,hi),c=upperHigh.process(a.high,hi);
            return {b.low+b.high,c.low,c.high};
        }
    };
    std::array<Channel,2> channels{};Ramp lower,upper;double rate=0.,lastLow=0.,lastHigh=0.;unsigned ramp=0;
};
}
