#pragma once
#include "ThreeBandCrossoverFFT.h"
#include "StereoCompressorCore.h"

namespace synthcat::dynamics {
// Fixed-configuration prototype. All three band detectors stay independent.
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
        for(std::size_t k=0;k<3;++k){
            next.compressors[k].configure(fs,settings[k].dynamics,30.);
            next.modes[k]=settings[k].mode==DetectorMode::RMS?DetectorMode::RMS:DetectorMode::Peak;
            next.links[k]=std::isfinite(settings[k].link)?std::clamp(settings[k].link,0.,1.):1.;
        }
        next.reset();*this=std::move(next);return true;
    }
    void reset() noexcept {left.reset();right.reset();for(auto& c:compressors)c.reset();}
    std::size_t latencySamples() const noexcept {return left.latencySamples();}
    ThreeBandFrame process(float l,float r) noexcept {
        if(!latencySamples())return {};
        const auto a=left.process(l),b=right.process(r);
        const std::array<double,3> x{a.low,a.mid,a.high},y{b.low,b.mid,b.high};
        ThreeBandFrame result;
        for(std::size_t k=0;k<3;++k){
            const auto g=compressors[k].process(x[k],y[k],modes[k],links[k]);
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
    ThreeBandCrossoverFFT left,right;
    std::array<StereoCompressorCore,3> compressors{};
    std::array<DetectorMode,3> modes{};
    std::array<double,3> links{1.,1.,1.};
};
} // namespace synthcat::dynamics
