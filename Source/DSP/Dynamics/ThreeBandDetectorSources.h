#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::dynamics {
// Candidate, audio-thread-owned. Inputs must already be split and aligned
// by the owning crossover engine; this class does not filter or delay audio.
class ThreeBandDetectorSources final {
public:
    enum class Source : unsigned { internal, pre, external };
    using Bands = std::array<std::array<double,2>,3>;
    using Sources = std::array<Source,3>;
    struct Key { Bands bands{}; bool available=false; };
    void prepare(double fs, Sources initial={}) noexcept {
        fs=std::isfinite(fs)?std::clamp(fs,8000.,384000.):48000.;
        length=static_cast<unsigned>(std::llround(fs*.020));
        reset(initial);
    }
    void reset(Sources initial={}) noexcept {
        for(std::size_t k=0;k<3;++k){auto& a=lanes[k];a.target=index(initial[k]);a.w={};a.w[a.target]=1.;a.start=a.w;a.remaining=0;}
    }
    void setTargets(Sources sources) noexcept {
        for(std::size_t k=0;k<3;++k){auto& a=lanes[k];const auto t=index(sources[k]);if(t!=a.target){a.start=a.w;a.target=t;a.remaining=length;}}
    }
    Bands next(const Bands& local, const Key& pre, const Key& external) noexcept {
        Bands result{};
        for(std::size_t k=0;k<3;++k){
            auto& a=lanes[k];
            if(a.remaining){const double t=1.-double(--a.remaining)/length;for(unsigned j=0;j<3;++j)a.w[j]=(1.-t)*a.start[j]+(j==a.target?t:0.);}
            // Exact legacy path: downstream StereoCompressorCore sanitizes.
            if(a.w[0]==1.) {result[k]=local[k];continue;}
            for(unsigned c=0;c<2;++c){const double l=mag(local[k][c]);const double p=pre.available?mag(pre.bands[k][c]):l;const double e=external.available?mag(external.bands[k][c]):l;result[k][c]=a.w[0]*l+a.w[1]*p+a.w[2]*e;}
        }
        return result;
    }
private:
    struct Lane{std::array<double,3> w{1.,0.,0.},start=w;unsigned target=0,remaining=0;};
    static unsigned index(Source s) noexcept {auto i=static_cast<unsigned>(s);return i<3?i:0;}
    static double mag(double x) noexcept{return std::isfinite(x)?std::min(std::abs(x),1e6):0.;}
    std::array<Lane,3> lanes{};unsigned length=960;
};
}
