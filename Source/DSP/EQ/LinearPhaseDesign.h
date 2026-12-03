#pragma once
#include "StaticSlotEngine.h"
#include <vector>

namespace synthcat::eq {
// 8.7a offline design. Type-I symmetric FIR, sampled magnitude of the
// existing static EQ. All-pass is deliberately unsupported (phase-only).
// Not a real-time convolver. Allocation and FFT design off audio thread.
enum class LinearResolution : unsigned { low, medium, high };
inline unsigned linearDelay(LinearResolution r) noexcept {
    switch(r){case LinearResolution::low:return 512;case LinearResolution::medium:return 2048;case LinearResolution::high:return 8192;}
    return 0;
}
inline constexpr double linearPi=3.1415926535897932384626433832795;
// In-place radix-2 FFT. Inverse includes normalization. No internal allocation.
inline bool linearFFT(std::vector<std::complex<double>>& x,bool inverse) noexcept {
    const auto n=x.size();if(n==0||(n&(n-1)))return false;
    for(std::size_t i=1,j=0;i<n;++i){auto bit=n>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(x[i],x[j]);}
    for(std::size_t len=2;len<=n;len*=2){
        const auto step=std::polar(1.,(inverse?2.:-2.)*linearPi/static_cast<double>(len));
        for(std::size_t i=0;i<n;i+=len){std::complex<double> w=1.;for(std::size_t j=0;j<len/2;++j){const auto a=x[i+j],b=w*x[i+j+len/2];x[i+j]=a+b;x[i+j+len/2]=a-b;w*=step;}}
        if(len==n)break;
    }
    if(inverse)for(auto& v:x)v/=static_cast<double>(n);
    return true;
}
struct LinearTarget {
    using Kernel=std::variant<Coeff,TiltDesign,CutDesign,ResonantCutDesign>;
    Kernel kernel{};
    bool identity=true;
    double rate=0.;
    bool configure(double fs,const SlotSettings& s) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||static_cast<unsigned>(s.shape)>9||static_cast<unsigned>(s.placement)>4||
           !std::isfinite(s.hz)||s.hz<10.||s.hz>30000.||!std::isfinite(s.gainDb)||std::abs(s.gainDb)>30.||
           !std::isfinite(s.q)||s.q<.1||s.q>30.||!std::isfinite(s.shelfSlope)||s.shelfSlope<.1||s.shelfSlope>1.||
           !std::isfinite(s.order)||s.order<1.||s.order>16.)return false;
        LinearTarget d;d.rate=fs;
        if(!s.enabled){*this=d;return true;}
        switch(s.shape){
        case SlotShape::bell:case SlotShape::lowShelf:case SlotShape::highShelf:{
            Coeff c;const auto sh=s.shape==SlotShape::bell?Shape::bell:s.shape==SlotShape::lowShelf?Shape::lowShelf:Shape::highShelf;
            if(!design(fs,Settings{sh,s.hz,s.gainDb,s.q,s.shelfSlope},c))return false;
            d.kernel=c;d.identity=s.gainDb==0.;break;}
        case SlotShape::tiltShelf:case SlotShape::flatTilt:{
            TiltDesign t;if(!design(fs,TiltSettings{s.shape==SlotShape::tiltShelf?TiltShape::shelf:TiltShape::flat,s.hz,s.gainDb,s.shelfSlope},t))return false;
            d.kernel=t;d.identity=s.gainDb==0.;break;}
        case SlotShape::lowCut:case SlotShape::highCut:{
            ResonantCutDesign c;if(!design(fs,ResonantCutSettings{s.shape==SlotShape::lowCut?CutShape::lowCut:CutShape::highCut,s.hz,s.order,s.q},c))return false;
            d.kernel=c;d.identity=false;break;}
        case SlotShape::notch:case SlotShape::bandPass:{
            if(std::floor(s.order)!=s.order)return false;
            CutDesign c;if(!design(fs,VariableShapeSettings{s.shape==SlotShape::notch?VariableShape::notch:VariableShape::bandPass,s.hz,s.q,static_cast<unsigned>(s.order)},c))return false;
            d.kernel=c;d.identity=false;break;}
        case SlotShape::allPass:return false;
        }
        *this=d;return true;
    }
    double magnitude(double hz) const noexcept {
        if(identity)return 1.;
        return std::abs(std::visit([&](const auto& k){if constexpr(std::is_same_v<std::decay_t<decltype(k)>,Coeff>)return centeredResponse(k,rate,hz);else return response(k,rate,hz);},kernel));
    }
};
enum class LinearWindow : unsigned { hann, positive };
// Autocorrelation of a continuous Hann pulse of unit duration; its Fourier
// transform is nonnegative. Sampling the autocorrelation retains that property.
inline double linearWindowWeight(unsigned k,unsigned d,LinearWindow window) noexcept {
    if(k==0)return 1.;
    if(k>=d)return 0.;
    const double x=static_cast<double>(k)/d;
    if(window==LinearWindow::hann)return .5+.5*std::cos(linearPi*x);
    // Use complementary coordinate for improved cancellation near the end.
    const double t=1.-x,w=2.*linearPi*t;
    return std::max(0.,t*(2.+std::cos(w))/3.-std::sin(w)/(2.*linearPi));
}
struct LinearFIR {
    double rate=0.;unsigned delay=0;std::vector<double> taps;
    // Signed zero-phase amplitude; a negative approximation has an extra pi phase.
    double amplitude(double hz) const noexcept {
        if(taps.empty()||rate<=0.||taps.size()!=2u*delay+1u)return 0.;
        const double w=2.*linearPi*hz/rate;double a=taps[delay];
        for(unsigned k=1;k<=delay;++k)a+=2.*taps[delay+k]*std::cos(w*k);
        return a;
    }
};
inline bool designLinearFIR(double fs,const SlotSettings& s,LinearResolution r,LinearFIR& out,LinearWindow window=LinearWindow::positive) {
    const unsigned d=linearDelay(r);LinearTarget target;
    if(!d||static_cast<unsigned>(window)>1||!target.configure(fs,s))return false;
    LinearFIR next;next.rate=fs;next.delay=d;next.taps.resize(2u*d+1u);
    if(target.identity){next.taps[d]=1.;out=std::move(next);return true;}
    // Oversampled grid reduces circular aliasing of the impulse. The default
    // nonnegative spectral smoothing window trades resolution for sign preservation. No forced floor,
    // endpoint normalization or absolute-value postprocessing of the FIR.
    const unsigned n=8u*d;std::vector<std::complex<double>> bins(n);
    for(unsigned k=0;k<=n/2;++k){const double m=target.magnitude(fs*k/n);if(!std::isfinite(m)||m<0.)return false;bins[k]=m;if(k&&k<n/2)bins[n-k]=m;}
    if(!linearFFT(bins,true))return false;
    next.taps[d]=bins[0].real();
    for(unsigned k=1;k<=d;++k){const double w=linearWindowWeight(k,d,window);const double v=.5*(bins[k].real()+bins[n-k].real())*w;if(!std::isfinite(v))return false;next.taps[d-k]=next.taps[d+k]=v;}
    if(!std::isfinite(next.taps[d]))return false;
    out=std::move(next);return true;
}
// Deliberately slow reference streaming convolver (not the production FFT).
// prepare allocates; process never allocates. One independent lane per channel.
class LinearDirectReference {
public:
    bool prepare(const LinearFIR& f){
        if(!std::isfinite(f.rate)||f.rate<8000.||f.rate>384000.||!(f.delay==512||f.delay==2048||f.delay==8192)||f.taps.size()!=2u*f.delay+1u)return false;
        for(std::size_t i=0;i<f.taps.size();++i)if(!std::isfinite(f.taps[i])||f.taps[i]!=f.taps[f.taps.size()-1-i])return false;
        auto h=f.taps;std::vector<double> x(h.size());taps.swap(h);ring.swap(x);pos=0;return true;
    }
    void reset() noexcept {std::fill(ring.begin(),ring.end(),0.);pos=0;}
    unsigned latency() const noexcept {return taps.empty()?0:static_cast<unsigned>(taps.size()/2);}
    double process(double x) noexcept {
        if(taps.empty())return std::isfinite(x)?x:0.;
        ring[pos]=std::isfinite(x)?x:0.;double y=0.;auto j=pos;
        for(double h:taps){y+=h*ring[j];j=j?j-1:ring.size()-1;}
        if(++pos==ring.size())pos=0;
        if(!std::isfinite(y)){reset();return 0.;}return y;
    }
private:std::vector<double> taps,ring;std::size_t pos=0;
};
}
