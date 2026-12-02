#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>

namespace synthcat::dynamics {
// Experimental streaming spectral mixer. Fixed N additional samples of latency.
// Single processing owner; prepare/reset quiescent. No heap storage or host calls.
// Independent per-channel phase interpolation is NOT a stereo-coherence guarantee.
template<std::size_t N> class ThreeBandPhaseAwareWola {
    static_assert(N==256||N==512||N==1024,"tested window sizes only");
    using Complex=std::complex<double>;
    static constexpr std::size_t hop=N/8;
    static constexpr double pi=3.1415926535897932384626433832795;
public:
    using Frame=std::array<double,2>;
    static constexpr std::size_t latencySamples() noexcept{return N;}
    void prepare(double initialWeight=0.) noexcept {
        for(std::size_t i=0;i<N;++i)win[i]=std::sqrt(.5-.5*std::cos(2*pi*double(i)/N));
        for(std::size_t i=0;i<N/2;++i)roots[i]=std::polar(1.,-2*pi*double(i)/N);
        reverse[0]=0;for(std::size_t i=1;i<N;++i)reverse[i]=(reverse[i/2]>>1)|((i&1)?N/2:0);
        reset(initialWeight);ready=true;
    }
    void reset(double initialWeight=0.) noexcept {
        a.fill({});b.fill({});out.fill({});weights.fill(cleanWeight(initialWeight));pos=age=0;
    }
    Frame process(Frame x,Frame y,double w) noexcept {
        if(!ready)return {};
        const auto result=out[pos];out[pos]={};
        for(std::size_t c=0;c<2;++c){a[pos][c]=finite(x[c]);b[pos][c]=finite(y[c]);}
        weights[pos]=cleanWeight(w);
        pos=(pos+1)%N;
        if(++age==hop){age=0;render();}
        return result;
    }
private:
    static double finite(double x) noexcept{return std::isfinite(x)?x:0.;}
    static double cleanWeight(double x) noexcept{return std::clamp(finite(x),0.,1.);}
    void fft(std::array<Complex,N>& x,bool inv)const noexcept {
        for(std::size_t i=0;i<N;++i)if(i<reverse[i])std::swap(x[i],x[reverse[i]]);
        for(std::size_t len=2;len<=N;len*=2){const auto stride=N/len;for(std::size_t i=0;i<N;i+=len)for(std::size_t j=0;j<len/2;++j){const auto root=roots[j*stride],v=x[i+j+len/2]*(inv?std::conj(root):root),u=x[i+j];x[i+j]=u+v;x[i+j+len/2]=u-v;}}
        if(inv)for(auto& v:x)v/=double(N);
    }
    void render() noexcept {
        const double w=weights[(pos+N/2)%N];
        constexpr double norm=double(N)/(2*hop);
        if(w==0.||w==1.){
            const auto& src=w==0.?a:b;
            for(std::size_t i=0;i<N;++i){const auto j=(pos+i)%N;const double g=win[i]*win[i]/norm;for(std::size_t c=0;c<2;++c)out[j][c]+=src[j][c]*g;}
            return;
        }
        for(std::size_t c=0;c<2;++c){
            for(std::size_t i=0;i<N;++i){const auto j=(pos+i)%N;A[i]={a[j][c]*win[i],0.};B[i]={b[j][c]*win[i],0.};}
            fft(A,false);fft(B,false);
            for(std::size_t k=0;k<=N/2;++k){const auto x=A[k],y=B[k];if(k==0||k==N/2){A[k]={(1.-w)*x.real()+w*y.real(),0.};continue;}
                const double ma=std::abs(x),mb=std::abs(y),ph=ma<1e-12?std::arg(y):std::arg(x);
                const double d=ma<1e-12||mb<1e-12?0.:std::arg(y*std::conj(x));
                A[k]=std::polar((1.-w)*ma+w*mb,ph+w*d);A[N-k]=std::conj(A[k]);
            }
            fft(A,true);for(std::size_t i=0;i<N;++i)out[(pos+i)%N][c]+=A[i].real()*win[i]/norm;
        }
    }
    bool ready=false;std::size_t pos=0,age=0;
    std::array<double,N> win{},weights{};std::array<std::size_t,N> reverse{};
    std::array<Complex,N/2> roots{};std::array<Complex,N> A{},B{};
    std::array<Frame,N> a{},b{},out{};
};
}
