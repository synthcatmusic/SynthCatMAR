#pragma once
#include <cmath>
#include <algorithm>
namespace synthcat::eq {
// Independent attenuation-depth envelope, not a static EQ magnitude response.
// Legacy regions retain hard bounds and identical arithmetic in the engine.
enum class SpectralEnvelopeShape : unsigned { region, bell, lowShelf, highShelf };
struct SpectralBandEnvelope {
    SpectralEnvelopeShape shape=SpectralEnvelopeShape::region;
    double hz=1000.,q=1.;
    bool valid() const noexcept {
        return static_cast<unsigned>(shape)<=3&&std::isfinite(hz)&&hz>=10.&&hz<=30000.&&std::isfinite(q)&&q>=.1&&q<=30.;
    }
    bool operator==(const SpectralBandEnvelope& other) const noexcept {
        return shape==other.shape&&hz==other.hz&&q==other.q;
    }
    double weight(double f) const noexcept {
        if(!valid()||!std::isfinite(f)||f<0.)return 0.;
        if(shape==SpectralEnvelopeShape::region)return 1.;
        if(f==0.)return shape==SpectralEnvelopeShape::lowShelf?1.:0.;
        const double x=q*(std::log2(f)-std::log2(hz));
        if(shape==SpectralEnvelopeShape::bell)return std::exp2(-4.*x*x);
        const double high=.5+.5*std::tanh(2.1972245773362193828*x);
        return shape==SpectralEnvelopeShape::highShelf?high:1.-high;
    }
};
}
