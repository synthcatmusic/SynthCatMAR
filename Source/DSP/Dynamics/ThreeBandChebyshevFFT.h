#pragma once
#include "ThreeBandCrossoverReference.h"
#include <complex>
#include <utility>
#include <limits>

namespace synthcat::dynamics {
// Research only: local Chebyshev bases, partitioned overlap-save, packed stereo.
// Output-time cutoff trajectory is buffered by one partition, just like audio.
// Prepare allocates; targets/process/reset are single-owner operations.
class ThreeBandChebyshevFFT {
public:
    using Bands=ThreeBandCrossoverReference::Bands;
    struct Stereo { Bands left,right; };
    static constexpr unsigned degree=7, rank=degree+1;
    bool prepare(double fs,double low=180.,double high=2500.,std::size_t p=256) {
        if(!std::isfinite(fs)||fs<44100.||fs>192000.||!valid(low,high)||(p!=128&&p!=256&&p!=512))return false;
        ThreeBandChebyshevFFT a;
        a.half=static_cast<std::size_t>(std::llround(fs*.020));a.block=p;a.n=2*p;a.parts=(2*a.half+1+p-1)/p;
        a.roots.resize(p);a.reverse.resize(a.n);a.work.resize(a.n);a.sum.resize(a.n);a.spectra.resize(a.parts*a.n);
        a.input.resize(a.n);a.dry.resize(a.half+p+1);a.output.resize(p);a.lowerOut.resize(p);a.upperOut.resize(p);
        a.lowHz.resize(p);a.highHz.resize(p);
        for(std::size_t j=0;j<p;++j){const auto w=-2*pi*j/a.n;a.roots[j]={std::cos(w),std::sin(w)};}
        for(std::size_t j=1;j<a.n;++j)a.reverse[j]=(a.reverse[j/2]>>1)|((j&1)?p:0);
        a.build(a.lower,fs,150.,800.);a.build(a.upper,fs,1500.,8000.);
        a.setTargets(low,high);a.reset();*this=std::move(a);return true;
    }
    bool setTargets(double l,double h) noexcept {if(!block||!valid(l,h))return false;lo.set(l,half);hi.set(h,half);return true;}
    std::size_t latencySamples() const noexcept {return half+block;}
    std::size_t bankBytes() const noexcept {return (lower.filters.size()+upper.filters.size())*sizeof(C);}
    void reset() noexcept {
        std::fill(input.begin(),input.end(),C{});std::fill(spectra.begin(),spectra.end(),C{});std::fill(dry.begin(),dry.end(),C{});
        std::fill(output.begin(),output.end(),Stereo{});fill=head=pos=0;lo.snap();hi.snap();
    }
    Stereo process(float l,float r) noexcept {
        if(!block)return {};
        const C x{finite(l),finite(r)};dry[pos]=x;pos=(pos+1==dry.size()?0:pos+1);
        const auto d=dry[pos];auto y=output[fill];
        y.left.high=d.real()-y.left.low-y.left.mid;y.right.high=d.imag()-y.right.low-y.right.mid;
        input[block+fill]=x;lowHz[fill]=lo.next();highHz[fill]=hi.next();
        if(++fill==block){convolve();fill=0;}
        return y;
    }
    bool processBlock(const float* l,const float* r,Stereo* y,std::size_t count) noexcept {
        if(!block||count>2048||(count&&(!l||!r||!y)))return false;
        for(std::size_t i=0;i<count;++i)y[i]=process(l[i],r[i]);
        return true;
    }
private:
    using C=std::complex<double>;
    static constexpr double pi=3.141592653589793238462643383279502884;
    struct Ramp {double value=0.,target=0.,step=0.;std::size_t remain=0;
        void set(double x,std::size_t n) noexcept {if(x!=target){target=x;remain=n;step=(x-value)/n;}}
        void snap() noexcept {value=target;remain=0;step=0.;}
        double next() noexcept {if(remain){if(--remain==0)snap();else value+=step;}return value;}
    };
    struct Bank {double lo=0.,width=0.;std::size_t cells=0;std::vector<C> filters;
        std::size_t cell(double hz) const noexcept {return std::min(static_cast<std::size_t>(std::max(0.,(hz-lo)/width)),cells-1);}
        double t(double hz,std::size_t s) const noexcept {return std::clamp(2*(hz-lo)/width-2*double(s)-1.,-1.,1.);}
    };
    static bool valid(double l,double h) noexcept {return std::isfinite(l)&&std::isfinite(h)&&l>=150&&l<=800&&h>=1500&&h<=8000;}
    static double finite(float x) noexcept {return std::isfinite(x)?x:0.;}
    void fft(std::vector<C>& x,bool inverse) const noexcept {
        for(std::size_t i=0;i<n;++i)if(i<reverse[i])std::swap(x[i],x[reverse[i]]);
        for(std::size_t len=2;len<=n;len*=2){const auto stride=n/len;
            for(std::size_t i=0;i<n;i+=len)for(std::size_t j=0;j<len/2;++j){const auto w=roots[j*stride];const auto v=x[i+j+len/2]*(inverse?std::conj(w):w);const auto u=x[i+j];x[i+j]=u+v;x[i+j+len/2]=u-v;}}
        if(inverse)for(auto& v:x)v/=double(n);
    }
    void build(Bank& b,double fs,double first,double last){
        b.lo=first;b.cells=static_cast<std::size_t>(std::ceil((last-first)/80.));b.width=(last-first)/b.cells;
        b.filters.resize(b.cells*rank*parts*n);
        const auto taps=2*half+1;std::vector<double> anchors(rank*taps),coeff(rank*taps),win(taps);
        std::array<double,rank> angles{};
        for(unsigned j=0;j<rank;++j)angles[j]=pi*(j+.5)/rank;
        for(std::size_t j=0;j<taps;++j){const double v=pi*double(j)/half;win[j]=.42-.5*std::cos(v)+.08*std::cos(2*v);}
        for(std::size_t s=0;s<b.cells;++s){
            for(unsigned k=0;k<rank;++k){const double fc=first+b.width*(s+.5+.5*std::cos(angles[k]));double norm=0.;
                for(std::size_t j=0;j<taps;++j){const double t=double(j)-half;const double h=win[j]*(t==0.?2*fc/fs:std::sin(2*pi*fc*t/fs)/(pi*t));anchors[k*taps+j]=h;norm+=h;}
                for(std::size_t j=0;j<taps;++j)anchors[k*taps+j]/=norm;}
            for(unsigned d=0;d<rank;++d)for(std::size_t j=0;j<taps;++j){double c=0.;for(unsigned k=0;k<rank;++k)c+=anchors[k*taps+j]*std::cos(d*angles[k]);coeff[d*taps+j]=c*(d==0?1.:2.)/rank;}
            for(unsigned d=0;d<rank;++d)for(std::size_t p=0;p<parts;++p){std::fill(work.begin(),work.end(),C{});
                for(std::size_t j=0;j<block&&p*block+j<taps;++j)work[j]=coeff[d*taps+p*block+j];
                fft(work,false);std::copy(work.begin(),work.end(),b.filters.begin()+((s*rank+d)*parts+p)*n);}
        }
    }
    void render(const Bank& b,const std::vector<double>& hz,std::vector<C>& out) noexcept {
        std::fill(out.begin(),out.end(),C{});
        // Every visited cell is evaluated once per partition. No heap activity or unbounded retry.
        std::array<bool,82> visited{}; // ceil(6500/80)=82; bank ranges fixed.
        for(std::size_t j=0;j<block;++j)visited[b.cell(hz[j])]=true;
        for(std::size_t s=0;s<b.cells;++s)if(visited[s]){
            for(unsigned d=0;d<rank;++d){std::fill(sum.begin(),sum.end(),C{});auto index=head;
                for(std::size_t p=0;p<parts;++p){const auto* x=spectra.data()+index*n;const auto* h=b.filters.data()+((s*rank+d)*parts+p)*n;
                    for(std::size_t k=0;k<n;++k)sum[k]+=x[k]*h[k];
                    index=index==0?parts-1:index-1;}
                fft(sum,true);
                for(std::size_t j=0;j<block;++j)if(b.cell(hz[j])==s){const double t=b.t(hz[j],s);double a=1.,v=t;
                    for(unsigned k=1;k<d;++k){const double next=2*t*v-a;a=v;v=next;}
                    out[j]+=sum[block+j]*(d==0?1.:v);}
            }
        }
    }
    void convolve() noexcept {
        std::copy(input.begin(),input.end(),work.begin());fft(work,false);std::copy(work.begin(),work.end(),spectra.begin()+head*n);
        render(lower,lowHz,lowerOut);render(upper,highHz,upperOut);
        for(std::size_t j=0;j<block;++j){const auto a=lowerOut[j],b=upperOut[j];output[j]={{a.real(),b.real()-a.real(),0.},{a.imag(),b.imag()-a.imag(),0.}};}
        std::copy(input.begin()+block,input.end(),input.begin());head=(head+1==parts?0:head+1);
    }
    Bank lower,upper;Ramp lo,hi;std::size_t half=0,block=0,n=0,parts=0,head=0,fill=0,pos=0;
    std::vector<std::size_t> reverse;std::vector<C> roots,work,sum,spectra,input,dry,lowerOut,upperOut;
    std::vector<double> lowHz,highHz;std::vector<Stereo> output;
};
}
