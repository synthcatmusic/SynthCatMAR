#pragma once
#include "StaticBiquad.h"
#include <cstddef>

namespace synthcat::eq {
// Fixed-coefficient research filters. Gain = signed end-to-end tilt in dB.
// Positive gain lifts highs. The requested pivot is unity after prewarping.
// Flat Tilt approximates a log-frequency line over a finite audio interval.
enum class TiltShape { shelf, flat };
struct TiltSettings { TiltShape shape=TiltShape::shelf; double hz=1000., gainDb=0., shelfSlope=1.; };
struct TiltDesign {
    static constexpr std::size_t capacity=16;
    std::array<Coeff,capacity> sections{};
    std::size_t count=0;
    double scale=1.;
};
inline double flatTiltUpperHz(double fs) noexcept {return std::min(30000.,.49*fs);}
// Evaluate the polynomial in a centered basis; preserves accuracy near DC.
inline std::complex<double> centeredResponse(Coeff c,double fs,double hz) noexcept {
    constexpr double pi=3.1415926535897932384626433832795;
    const double w=2.*pi*hz/fs, sh=std::sin(w*.5), sin=std::sin(w);
    const auto polynomial=[&](double b0,double b1,double b2){return std::complex<double>{(b0+b1+b2)-2.*(b0+b2)*sh*sh,(b0-b2)*sin};};
    return polynomial(c.b0,c.b1,c.b2)/polynomial(1.,c.a1,c.a2);
}
inline std::complex<double> response(const TiltDesign& d,double fs,double hz) noexcept {
    std::complex<double> h=d.scale;
    for(std::size_t i=0;i<d.count;++i)h*=centeredResponse(d.sections[i],fs,hz);
    return h;
}
inline bool design(double fs,TiltSettings s,TiltDesign& out) noexcept {
    if(!std::isfinite(fs)||fs<8000.||fs>384000.||!std::isfinite(s.hz)||s.hz<10.||s.hz>30000.||!std::isfinite(s.gainDb)||std::abs(s.gainDb)>30.||!std::isfinite(s.shelfSlope)||s.shelfSlope<.1||s.shelfSlope>1.||static_cast<unsigned>(s.shape)>1)return false;
    TiltDesign d;
    if(s.gainDb==0.){out=d;return true;}
    const double pivot=effectiveHz(fs,s.hz);
    if(s.shape==TiltShape::shelf){
        d.count=2;
        if(!design(fs,Settings{Shape::lowShelf,pivot,-s.gainDb*.5,1.,s.shelfSlope},d.sections[0])||!design(fs,Settings{Shape::highShelf,pivot,s.gainDb*.5,1.,s.shelfSlope},d.sections[1]))return false;
    }else{
        constexpr double pi=3.1415926535897932384626433832795;
        d.count=TiltDesign::capacity;
        const double g=std::pow(10.,s.gainDb/(20.*d.count)), root=std::sqrt(g), span=std::log(flatTiltUpperHz(fs)/10.);
        for(std::size_t i=0;i<d.count;++i){
            const double center=10.*std::exp(span*(i+.5)/d.count), t=std::tan(pi*center/fs), a=1./root+t;
            d.sections[i]={(root+t)/a,(t-root)/a,0.,(t-1./root)/a,0.};
            if(!stable(d.sections[i]))return false;
        }
    }
    d.scale=1./std::abs(response(d,fs,pivot));
    if(!std::isfinite(d.scale)||d.scale<=0.)return false;
    out=d;return true;
}
class TiltSection {
public:
    bool set(const TiltDesign& d) noexcept {
        if(d.count>d.capacity||!std::isfinite(d.scale)||d.scale<=0.)return false;
        for(std::size_t i=0;i<d.count;++i)if(!stable(d.sections[i]))return false;
        for(std::size_t i=0;i<d.count;++i)(void)sections[i].set(d.sections[i]);
        count=d.count;scale=d.scale;reset();return true;
    }
    void reset() noexcept {for(auto& s:sections)s.reset();}
    double process(double x) noexcept {
        if(!std::isfinite(x))x=0.;
        for(std::size_t i=0;i<count;++i)x=sections[i].process(x);
        x*=scale;if(!std::isfinite(x)){reset();return 0.;}return x;
    }
private:
    std::array<Section,TiltDesign::capacity> sections{};
    std::size_t count=0;double scale=1.;
};
}
