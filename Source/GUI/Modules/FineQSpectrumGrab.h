#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::gui::fineq {
struct SpectrumPeak {double hz=0.,db=0.,prominence=0.;};
struct SpectrumPeaks {
    static constexpr std::size_t capacity=12;
    std::array<SpectrumPeak,capacity> points{};
    std::size_t count=0;
};
// Worker-side peak detection on the original linear-frequency, smoothed power
// bins. No UI resampling or additional FFT. Do not claim sub-bin resolution:
// parabolic interpolation is only an estimate for isolated spectral peaks.
template<std::size_t N> SpectrumPeaks detectSpectrumPeaks(const std::array<double,N>& power,double rate) noexcept {
    static_assert(N>=5);
    SpectrumPeaks out;
    if(!std::isfinite(rate)||rate<8000.||rate>384000.)return out;
    std::array<double,N> db{};
    for(std::size_t i=0;i<N;++i){
        if(!std::isfinite(power[i])||power[i]<0.)return {};
        db[i]=10.*std::log10(std::max(1.e-16,power[i]));
    }
    const double bin=rate/(2.*double(N-1)),top=std::min(rate*.499,30000.);
    std::array<SpectrumPeak,N> candidates{};std::size_t n=0;
    for(std::size_t i=2;i+2<N;){
        if(db[i]<=db[i-1]){++i;continue;}
        std::size_t j=i;while(j+1<N&&db[j+1]==db[i])++j;
        if(j+2>=N||db[j]<=db[j+1]){i=j+1;continue;}
        const double centre=.5*double(i+j);
        if(db[i]>=-75.&&centre>=3.&&centre*bin<=top){
            // Require a fall on BOTH sides, within roughly a quarter octave
            // (at least three bins). Reject broad slopes and weak noise-floor peaks.
            const auto radius=std::max(std::size_t(3),std::size_t(std::ceil(centre*.19)));
            const auto lo=i>radius?i-radius:0,hi=std::min(N-1,j+radius);
            double left=db[i-1],right=db[j+1];
            for(std::size_t k=lo;k<i;++k)left=std::min(left,db[k]);
            for(std::size_t k=j+1;k<=hi;++k)right=std::min(right,db[k]);
            const double prominence=db[i]-std::max(left,right);
            if(prominence>=6.){
                double offset=0.;
                if(i==j){const double curvature=db[i-1]-2.*db[i]+db[i+1];
                    if(curvature<0.)offset=std::clamp(.5*(db[i-1]-db[i+1])/curvature,-.5,.5);}
                const double hz=(centre+offset)*bin;
                if(hz>=std::max(10.,3.*bin)&&hz<=top)candidates[n++]={hz,db[i],prominence};
            }
        }
        i=j+1;
    }
    std::sort(candidates.begin(),candidates.begin()+n,[](const SpectrumPeak& a,const SpectrumPeak& b){
        if(a.db!=b.db)return a.db>b.db;
        if(a.prominence!=b.prominence)return a.prominence>b.prominence;
        return a.hz<b.hz;
    });
    for(std::size_t i=0;i<n&&out.count<out.capacity;++i){
        const auto& p=candidates[i];bool separated=true;
        for(std::size_t j=0;j<out.count;++j){const auto f=out.points[j].hz;
            if(std::abs(f-p.hz)<2.*bin||std::abs(std::log2(f/p.hz))<1./12.){separated=false;break;}}
        if(separated)out.points[out.count++]=p;
    }
    return out;
}
}
