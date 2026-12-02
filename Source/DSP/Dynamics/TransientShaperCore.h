#pragma once
#include <algorithm>
#include <cmath>
#include <limits>

namespace synthcat::dynamics {
struct TransientSettings { double attackDb=0., sustainDb=0.; };
struct TransientFrame { float left, right; double gainDb; };

// Linked stereo peak detector, single owner, zero lookahead. No dynamic storage.
class TransientShaperCore {
public:
    TransientShaperCore() noexcept { prepare(48000.); }
    void prepare(double fs, TransientSettings initial={}) noexcept {
        fs=std::isfinite(fs)?std::clamp(fs,8000.,384000.):48000.;
        rampLength=static_cast<unsigned>(std::round(fs*.020));
        fastAttack=coefficient(fs,1.); slowAttack=coefficient(fs,30.);
        fastRelease=coefficient(fs,20.); slowRelease=coefficient(fs,150.);
        gainSmooth=coefficient(fs,1.);
        setTargets(initial); reset();
    }
    void setTargets(TransientSettings s) noexcept {
        attack.set(bound(s.attackDb),rampLength);
        sustain.set(bound(s.sustainDb),rampLength);
    }
    void reset() noexcept {
        fast=onsetSlow=tailSlow=appliedDb=0.; attack.snap(); sustain.snap();
    }
    TransientFrame process(float l,float r) noexcept {
        l=finite(l);r=finite(r);
        const double peak=std::max(std::abs(static_cast<double>(l)),std::abs(static_cast<double>(r)));
        follow(fast,peak,fastAttack,fastRelease);
        follow(onsetSlow,peak,slowAttack,fastRelease);
        follow(tailSlow,peak,fastAttack,slowRelease);
        const double onset=std::max(0.,fast-onsetSlow)/(fast+1.e-5);
        const double tail=std::max(0.,tailSlow-fast)/(tailSlow+1.e-5);
        const double target=std::clamp(attack.next()*onset+sustain.next()*tail,-24.,24.);
        appliedDb+=gainSmooth*(target-appliedDb);
        if(std::abs(appliedDb)<1.e-12) appliedDb=0.;
        if(appliedDb==0.) return {l,r,0.};
        const double gain=std::pow(10.,appliedDb/20.);
        return {render(l,gain),render(r,gain),appliedDb};
    }
    double attackEnvelope() const noexcept { return fast; }
    double slowAttackEnvelope() const noexcept { return onsetSlow; }
    double slowReleaseEnvelope() const noexcept { return tailSlow; }
private:
    struct Ramp {
        double value=0., target=0., step=0.; unsigned remaining=0;
        void set(double v,unsigned n) noexcept {
            if(v==target)return;
            target=v;remaining=n;step=(target-value)/static_cast<double>(n);
        }
        void snap() noexcept {value=target;remaining=0;step=0.;}
        double next() noexcept {
            if(remaining && --remaining==0)snap();
            else if(remaining)value+=step;
            return value;
        }
    };
    static double bound(double x) noexcept {return std::isfinite(x)?std::clamp(x,-12.,12.):0.;}
    static double coefficient(double fs,double ms) noexcept {return -std::expm1(-1000./(fs*ms));}
    static void follow(double& e,double x,double a,double r) noexcept {
        e+=(x>e?a:r)*(x-e);
        if(e<1.e-30)e=0.;
    }
    static float finite(float x) noexcept {return std::isfinite(x)?x:0.f;}
    static float render(float x,double gain) noexcept {
        constexpr double limit=std::numeric_limits<float>::max();
        return static_cast<float>(std::clamp(static_cast<double>(x)*gain,-limit,limit));
    }
    Ramp attack,sustain;
    unsigned rampLength=960;
    double fastAttack=0.,slowAttack=0.,fastRelease=0.,slowRelease=0.,gainSmooth=0.;
    double fast=0.,onsetSlow=0.,tailSlow=0.,appliedDb=0.;
};
} // namespace synthcat::dynamics
