#pragma once
#include <algorithm>
#include <cmath>

namespace synthcat::dynamics {
// Single detector lane. Programme memory tracks requested attenuation, not audio.
// Time constants are prepared off the sample loop; no allocation or transcendentals in tick().
class CompressorAdaptiveRelease {
public:
    struct Coefficients { double fast, slow, charge, discharge; };
    static Coefficients prepare(double fs,double releaseMs) noexcept {
        fs=finiteClamp(fs,8000.,384000.,48000.);
        releaseMs=finiteClamp(releaseMs,1.,5000.,100.);
        const auto coefficient=[fs](double ms){return -std::expm1(-1000./(fs*ms));};
        return {coefficient(std::max(1.,releaseMs*.25)),coefficient(std::min(5000.,releaseMs*4.)),
                coefficient(100.),coefficient(500.)};
    }
    void reset() noexcept {memory=0.;}
    // Coefficients must be prepared or interpolated between prepared values.
    // Track even in Manual, so engaging Auto does not start with cold memory.
    double tick(double targetGainDb,double manual,const Coefficients& c,double autoMix) noexcept {
        const double demand=finiteClamp(-targetGainDb/12.,0.,1.,0.);
        memory=std::clamp(memory+(demand>memory?c.charge:c.discharge)*(demand-memory),0.,1.);
        if(memory<1.e-15)memory=0.;
        if(autoMix<=0.)return manual; // exact existing release coefficient
        const double adaptive=c.fast+(c.slow-c.fast)*memory;
        return autoMix>=1.?adaptive:manual+(adaptive-manual)*autoMix;
    }
    double programmeMemory() const noexcept {return memory;}
private:
    static double finiteClamp(double v,double lo,double hi,double fallback) noexcept {
        return std::isfinite(v)?std::clamp(v,lo,hi):fallback;
    }
    double memory=0.;
};
}
