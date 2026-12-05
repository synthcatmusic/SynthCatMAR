#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::dynamics {
// Original envelope/transfer models inspired by broad compressor categories.
// No analogue circuit, harmonic saturation or feedback topology is emulated.
enum class CompressorStyle { Digital, VCA, Opto, FET, VariMu };
inline constexpr std::array<const char*,5> compressorStyleNames{"Digital","VCA","Opto","FET","Vari-Mu"};
// APVTS choice index, never cast a nonfinite or unbounded host value.
inline CompressorStyle compressorStyleFromChoice(double index) noexcept {
    if(!std::isfinite(index))return CompressorStyle::Digital;
    return static_cast<CompressorStyle>(static_cast<unsigned>(std::floor(std::clamp(index,0.,4.)+.5)));
}
using CompressorStyleWeights=std::array<double,5>;
inline CompressorStyleWeights styleWeights(CompressorStyle s) noexcept {
    CompressorStyleWeights w{};
    const auto i=static_cast<unsigned>(s);w[i<w.size()?i:0]=1.;return w;
}
inline bool digitalStyle(const CompressorStyleWeights& w) noexcept {
    return w[0]==1.&&w[1]==0.&&w[2]==0.&&w[3]==0.&&w[4]==0.;
}
// Shape the nonnegative attenuation produced by the user's base knee/ratio.
// All endpoint curves have derivative in [0,1], hence preserve monotonic output
// and exact unity at ratio 1. VCA/FET share the Digital static transfer.
inline double styledTarget(double base,const CompressorStyleWeights& w) noexcept {
    if(digitalStyle(w)||base==0.||(w[2]==0.&&w[4]==0.))return base;
    const double a=-base;
    const double opto=a-3.*a/(a+6.);
    const double vari=a*a/(a+8.);
    return std::min(0.,base+w[2]*(a-opto)+w[4]*(a-vari));
}
// Bounded rational coefficient scaling. Multiplier describes relative response
// speed, not an exact time-constant multiplier at every sample rate.
inline double scaleStyleCoefficient(double a,double m) noexcept {
    return a*m/(1.+(m-1.)*a);
}
inline double styledCoefficient(double a,bool attacking,double target,double memory,
                                const CompressorStyleWeights& w) noexcept {
    if(digitalStyle(w))return a;
    const double demand=std::clamp(-target/12.,0.,1.);
    memory=std::clamp(memory,0.,1.);
    const double vca=attacking?1.35:1.15;
    const double opto=attacking?.65:(.85-.5*memory);
    const double fet=attacking?(1.8+1.2*demand):1.6;
    const double vari=attacking?.8:(1.1-.55*memory);
    // Interpolate coefficients, not envelope states. Continuous retargets use
    // the same six warm detector lanes and retain the current reduction.
    double result=a;
    if(w[1]!=0.)result+=w[1]*(scaleStyleCoefficient(a,vca)-a);
    if(w[2]!=0.)result+=w[2]*(scaleStyleCoefficient(a,opto)-a);
    if(w[3]!=0.)result+=w[3]*(scaleStyleCoefficient(a,fet)-a);
    if(w[4]!=0.)result+=w[4]*(scaleStyleCoefficient(a,vari)-a);
    return std::clamp(result,0.,1.);
}
}
