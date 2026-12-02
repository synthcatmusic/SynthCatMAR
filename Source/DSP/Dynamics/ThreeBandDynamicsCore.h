#pragma once
#include "ThreeBandCrossoverFFT.h"
#include "StereoCompressorCore.h"

namespace synthcat::dynamics {
// Fixed crossover, independently automated band detectors. Single processing owner.
struct ThreeBandSettings {
    CompressorSettings dynamics{-18.,1.,6.,10.,100.};
    DetectorMode mode=DetectorMode::Peak;
    double link=1.;
};
struct ThreeBandFrame {
    struct Band { double inputLeft=0.,inputRight=0.,outputLeft=0.,outputRight=0.; StereoGain gain{1.,1.}; };
    std::array<Band,3> bands{};
};
class ThreeBandDynamicsCore {
public:
    bool prepare(double fs,double lowHz=180.,double highHz=2500.,std::size_t partition=256,
                 const std::array<ThreeBandSettings,3>& settings={}) {
        ThreeBandDynamicsCore next;
        if(!next.left.prepare(fs,lowHz,highHz,partition)||!next.right.prepare(fs,lowHz,highHz,partition))return false;
        next.sampleRate=fs;
        next.rampSamples=static_cast<unsigned>(std::llround(fs*.020));
        for(std::size_t k=0;k<3;++k)next.compressors[k].configure(fs,settings[k].dynamics,30.);
        next.setDynamicsTargets(settings);
        next.reset();*this=std::move(next);return true;
    }
    // Targets may be supplied repeatedly or retargeted mid-ramp, on the processing owner.
    void setDynamicsTargets(const std::array<ThreeBandSettings,3>& settings) noexcept {
        if(!latencySamples())return;
        for(std::size_t k=0;k<3;++k){
            const auto& s=settings[k];auto& r=controls[k];
            const auto c=CompressorCore::prepareCurve(sampleRate,s.dynamics);
            r.threshold.set(c.threshold,rampSamples);r.slope.set(c.slope,rampSamples);
            r.knee.set(c.knee,rampSamples);r.attack.set(c.attack,rampSamples);r.release.set(c.release,rampSamples);
            r.mode.set(s.mode==DetectorMode::RMS?1.:0.,rampSamples);
            r.link.set(std::isfinite(s.link)?std::clamp(s.link,0.,1.):1.,rampSamples);
        }
    }
    void reset() noexcept {
        left.reset();right.reset();
        for(std::size_t k=0;k<3;++k){compressors[k].reset();controls[k].snap();compressors[k].setCurve(controls[k].curve());}
    }
    std::size_t latencySamples() const noexcept {return left.latencySamples();}
    ThreeBandFrame process(float l,float r) noexcept {
        if(!latencySamples())return {};
        const auto a=left.process(l),b=right.process(r);
        const std::array<double,3> x{a.low,a.mid,a.high},y{b.low,b.mid,b.high};
        ThreeBandFrame result;
        for(std::size_t k=0;k<3;++k){
            auto& r=controls[k];
            if(r.curveMoving())compressors[k].setCurve(r.curve());
            const auto g=compressors[k].processBlend(x[k],y[k],r.mode.next(),r.link.next());
            result.bands[k]={x[k],y[k],x[k]*g.left,y[k]*g.right,g};
        }
        return result;
    }
    // Mono callers duplicate input; only one output channel need be used. Nonoverlapping arrays.
    bool processBlock(const float* l,const float* r,ThreeBandFrame* out,std::size_t count) noexcept {
        if(!latencySamples()||count>2048||(count&&(!l||!r||!out)))return false;
        for(std::size_t i=0;i<count;++i)out[i]=process(l[i],r[i]);
        return true;
    }
private:
    struct Ramp {
        double value=0.,target=0.,step=0.;unsigned remaining=0;
        void set(double x,unsigned n) noexcept {if(x!=target){target=x;remaining=n;step=(x-value)/n;}}
        void snap() noexcept {value=target;remaining=0;step=0.;}
        double next() noexcept {if(remaining&&--remaining==0)snap();else if(remaining)value+=step;return value;}
    };
    struct Controls {
        Ramp threshold,slope,knee,attack,release,mode,link;
        bool curveMoving() const noexcept {return threshold.remaining||slope.remaining||knee.remaining||attack.remaining||release.remaining;}
        CompressorCore::Curve curve() noexcept {return {threshold.next(),slope.next(),knee.next(),attack.next(),release.next()};}
        void snap() noexcept {threshold.snap();slope.snap();knee.snap();attack.snap();release.snap();mode.snap();link.snap();}
    };
    ThreeBandCrossoverFFT left,right;
    std::array<StereoCompressorCore,3> compressors{};
    std::array<Controls,3> controls{};
    double sampleRate=48000.;
    unsigned rampSamples=960;
};
} // namespace synthcat::dynamics
