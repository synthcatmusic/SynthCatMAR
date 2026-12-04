#pragma once
#include "EQSpectrumModel.h"
#include "FineQCurveGeometry.h"
namespace synthcat::gui::fineq {
// Editor-session display preferences. Keep IDs 1..4 compatible with the
// original view selector. These do not change FFT or temporal measurement.
enum class AnalyzerSmoothing : unsigned { detail, soft, broad };
struct AnalyzerView {
    bool input=false,output=false;
    AnalyzerSmoothing smoothing=AnalyzerSmoothing::detail;
};
inline AnalyzerView analyzerView(int id) noexcept {
    if(id<2||id>10)return {};
    const unsigned i=unsigned(id-2),signal=i%3;
    return {signal!=1,signal!=0,static_cast<AnalyzerSmoothing>(i/3)};
}
// Triangular window on the logarithmic frequency grid; average linear power,
// never dB. Peak-relative evaluation avoids overflow even for extreme input.
// This is an optional presentation transform, not a spectral measurement.
template<std::size_t N> bool smoothAnalyzer(const std::array<float,N>& src,double rate,AnalyzerSmoothing mode,std::array<float,N>& out) noexcept {
    static_assert(N>=2);
    if(!std::isfinite(rate)||rate<8000.||rate>384000.||static_cast<unsigned>(mode)>2)return false;
    for(float x:src)if(!std::isfinite(x))return false;
    if(mode==AnalyzerSmoothing::detail){out=src;return true;}
    const double octaves=std::log2(EQGraphScale(rate).topHz/10.);
    const double halfWidth=mode==AnalyzerSmoothing::soft?1./12.:1./3.;
    const auto radius=std::min(N-1,std::max(std::size_t(1),std::size_t(std::ceil(halfWidth*(N-1)/octaves))));
    std::array<float,N> result{};
    for(std::size_t i=0;i<N;++i){
        const auto lo=i>radius?i-radius:0,hi=std::min(N-1,i+radius);
        double peak=src[lo],power=0.,weight=0.;
        for(auto j=lo;j<=hi;++j)peak=std::max(peak,double(src[j]));
        for(auto j=lo;j<=hi;++j){const double w=double(radius+1-(j>i?j-i:i-j));power+=w*std::pow(10.,(double(src[j])-peak)/10.);weight+=w;}
        result[i]=float(peak+10.*std::log10(power/weight));
    }
    out=result;return true;
}
struct AnalyzerDisplay {
    EQSpectrumResult result{};
    AnalyzerSmoothing smoothing=AnalyzerSmoothing::detail;
    bool valid=false;
    void clear() noexcept {valid=false;}
    bool update(const EQSpectrumResult& src,AnalyzerSmoothing mode) noexcept {
        if(valid&&smoothing==mode&&result.epoch==src.epoch&&result.captureToken==src.captureToken&&result.endSample==src.endSample&&result.rate==src.rate&&result.channels==src.channels)return true;
        auto next=src;
        if(!smoothAnalyzer(src.input,src.rate,mode,next.input)||!smoothAnalyzer(src.output,src.rate,mode,next.output)){clear();return false;}
        result=next;smoothing=mode;valid=true;return true;
    }
};
// Display-only interpolation between already measured, frequency-smoothed frames.
// A new capture or view mode snaps immediately; no blending across streams.
struct AnalyzerMotion {
    EQSpectrumResult result{},from{},target{};
    AnalyzerSmoothing mode=AnalyzerSmoothing::detail;
    bool valid=false;
    double start=0.;
    static constexpr double duration=1./30.;
    void clear() noexcept {valid=false;}
    void advance(double now) noexcept {
        if(!valid||!std::isfinite(now))return;
        const double mix=std::clamp((now-start)/duration,0.,1.);
        for(std::size_t i=0;i<result.input.size();++i){
            result.input[i]=float(double(from.input[i])+mix*(double(target.input[i])-double(from.input[i])));
            result.output[i]=float(double(from.output[i])+mix*(double(target.output[i])-double(from.output[i])));
        }
    }
    void update(const AnalyzerDisplay& display,double now) noexcept {
        if(!display.valid||!std::isfinite(now)){clear();return;}
        const auto& next=display.result;
        if(!valid||mode!=display.smoothing||target.epoch!=next.epoch||target.captureToken!=next.captureToken||target.rate!=next.rate||target.channels!=next.channels||next.endSample<target.endSample){
            result=from=target=next;mode=display.smoothing;start=now;valid=true;return;
        }
        advance(now);
        if(next.endSample==target.endSample)return;
        from=result;target=next;result=next;result.input=from.input;result.output=from.output;start=now;
    }
};
inline double analyzerY(double db) noexcept {return std::clamp(-db/100.,0.,1.);}
}
