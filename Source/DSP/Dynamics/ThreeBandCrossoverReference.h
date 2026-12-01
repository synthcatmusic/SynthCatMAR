#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace synthcat::dynamics {
// Fixed-frequency linear-phase FIR reference, not a production realtime engine.
// One instance per channel. All storage and coefficients are prepared offline.
class ThreeBandCrossoverReference {
public:
    struct Bands { double low=0., mid=0., high=0.; };
    bool prepare(double fs,double lowHz=180.,double highHz=2500.) {
        if(!std::isfinite(fs)||fs<44100.||fs>192000.||!std::isfinite(lowHz)||!std::isfinite(highHz)
            ||lowHz<150.||lowHz>800.||highHz<1500.||highHz>8000.||highHz>=fs*.5)return false;
        const auto m=static_cast<std::size_t>(std::llround(fs*.020));
        auto a=design(fs,lowHz,m),b=design(fs,highHz,m);
        std::vector<double> samples(2*m+1,0.);
        lower.swap(a);upper.swap(b);ring.swap(samples);half=m;position=0;return true;
    }
    void reset() noexcept {std::fill(ring.begin(),ring.end(),0.);position=0;}
    std::size_t latencySamples() const noexcept {return half;}
    Bands process(float input) noexcept {
        if(ring.empty())return {};
        ring[position]=std::isfinite(input)?static_cast<double>(input):0.;
        const auto size=ring.size();
        auto left=position,right=(position+1==size?0:position+1);
        double a=0.,b=0.;
        for(std::size_t k=0;k<half;++k){
            const double pair=ring[left]+ring[right];
            a+=lower[k]*pair;b+=upper[k]*pair;
            left=left==0?size-1:left-1;right=right+1==size?0:right+1;
        }
        const double delayed=ring[left];
        a+=lower[half]*delayed;b+=upper[half]*delayed;
        position=position+1==size?0:position+1;
        return {a,b-a,delayed-b};
    }
    const std::vector<double>& lowerHalf() const noexcept {return lower;}
    const std::vector<double>& upperHalf() const noexcept {return upper;}
private:
    static std::vector<double> design(double fs,double hz,std::size_t m) {
        constexpr double pi=3.141592653589793238462643383279502884;
        const double ratio=2.*hz/fs;
        std::vector<double> h(m+1);double sum=0.;
        for(std::size_t k=0;k<=m;++k){
            const double j=static_cast<double>(k)-static_cast<double>(m);
            const double arg=pi*ratio*j;
            const double ideal=j==0.?ratio:ratio*std::sin(arg)/arg;
            const double p=pi*static_cast<double>(k)/static_cast<double>(m);
            const double window=.42-.5*std::cos(p)+.08*std::cos(2.*p);
            h[k]=ideal*window;sum+=(k==m?1.:2.)*h[k];
        }
        for(auto& c:h)c/=sum;
        return h;
    }
    std::vector<double> lower,upper,ring;
    std::size_t half=0,position=0;
};
} // namespace synthcat::dynamics
