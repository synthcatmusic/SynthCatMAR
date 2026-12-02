#pragma once
#include "ThreeBandCrossoverReference.h"
#include <utility>

namespace synthcat::dynamics {
// Research prototype: direct symmetric convolution with piecewise cubic cutoff interpolation.
// Prepare is quiescent and may allocate. Targets and processing have one owner.
class ThreeBandTimeVaryingFIR {
public:
    using Bands=ThreeBandCrossoverReference::Bands;
    struct Stereo { Bands left,right; };
    struct Cutoffs { double low=180.,high=2500.; };
    bool prepare(double fs,double low=180.,double high=2500.,unsigned spacing=10) {
        if(!std::isfinite(fs)||fs<44100.||fs>192000.||!valid(low,high)||(spacing!=5&&spacing!=10))return false;
        ThreeBandTimeVaryingFIR next;
        next.half=static_cast<std::size_t>(std::llround(fs*.020));
        next.size=2*next.half+1;next.rampSamples=static_cast<unsigned>(std::llround(fs*.020));
        next.l.resize(2*next.size);next.r.resize(2*next.size);
        next.lower.build(fs,next.half,150,800,spacing);next.upper.build(fs,next.half,1500,8000,spacing);
        next.setTargets(low,high);next.reset();*this=std::move(next);return true;
    }
    bool setTargets(double low,double high) noexcept {
        if(!half||!valid(low,high))return false;
        lo.set(low,rampSamples);hi.set(high,rampSamples);return true;
    }
    void reset() noexcept {std::fill(l.begin(),l.end(),0.);std::fill(r.begin(),r.end(),0.);pos=0;lo.snap();hi.snap();}
    std::size_t latencySamples() const noexcept {return half;}
    std::size_t bankBytes() const noexcept {return (lower.data.size()+upper.data.size())*sizeof(double);}
    Cutoffs currentCutoffs() const noexcept {return {lo.value,hi.value};}
    Stereo process(float left,float right) noexcept {
        if(!half)return {};
        l[pos]=l[pos+size]=finite(left);r[pos]=r[pos+size]=finite(right);
        const double* x=l.data()+pos+1;const double* y=r.data()+pos+1;
        const auto a=lower.eval(lo.next(),x,y,half),b=upper.eval(hi.next(),x,y,half);
        const double dl=x[half],dr=y[half];if(++pos==size)pos=0;
        return {{a[0],b[0]-a[0],dl-b[0]},{a[1],b[1]-a[1],dr-b[1]}};
    }
    // Distinct valid arrays; invalid arguments do not advance state.
    bool processBlock(const float* lIn,const float* rIn,Stereo* out,std::size_t n) noexcept {
        if(!half||n>2048||(n&&(!lIn||!rIn||!out)))return false;
        for(std::size_t i=0;i<n;++i)out[i]=process(lIn[i],rIn[i]);
        return true;
    }
private:
    static bool valid(double l,double h) noexcept {return std::isfinite(l)&&std::isfinite(h)&&l>=150.&&l<=800.&&h>=1500.&&h<=8000.;}
    static double finite(float x) noexcept {return std::isfinite(x)?x:0.;}
    struct Ramp {
        double value=0.,target=0.,step=0.;unsigned remain=0;
        void set(double x,unsigned n) noexcept {if(x!=target){target=x;remain=n;step=(x-value)/n;}}
        void snap() noexcept {value=target;remain=0;step=0.;}
        double next() noexcept {if(remain){if(--remain==0)snap();else value+=step;}return value;}
    };
    struct Bank {
        std::vector<double> data;unsigned minHz=0,step=0,cells=0;
        void build(double fs,std::size_t m,unsigned lowerHz,unsigned upperHz,unsigned spacing) {
            minHz=lowerHz;step=spacing;cells=(upperHz-lowerHz)/spacing;
            const auto stride=m+1;data.resize((cells+3)*stride);
            constexpr double pi=3.141592653589793238462643383279502884;
            std::vector<double> w(stride);
            for(std::size_t j=0;j<=m;++j){const double p=pi*double(j)/double(m);w[j]=.42-.5*std::cos(p)+.08*std::cos(2*p);}
            for(unsigned k=0;k<cells+3;++k){
                const double fc=double(minHz)+(double(k)-1.)*step;
                double* h=data.data()+k*stride;double sum=0.;
                for(std::size_t j=0;j<=m;++j){const double t=double(j)-double(m);h[j]=w[j]*(t==0.?2*fc/fs:std::sin(2*pi*fc*t/fs)/(pi*t));sum+=(j==m?1.:2.)*h[j];}
                for(std::size_t j=0;j<=m;++j)h[j]/=sum;
            }
        }
        std::array<double,2> eval(double hz,const double* x,const double* y,std::size_t m) const noexcept {
            const double index=std::clamp((hz-minHz)/step,0.,double(cells));
            const auto cell=std::min(static_cast<unsigned>(index),cells-1);
            const double t=index-cell;const std::size_t stride=m+1;
            const double* a=data.data()+cell*stride;const double* b=a+stride;const double* c=b+stride;const double* d=c+stride;
#ifdef SYNTHCAT_TVFIR_SCALAR
            double sl=0.,sr=0.;
            if(t==0.||t==1.){
                const double* h=t==0.?b:c;
                for(std::size_t j=0;j<m;++j){sl+=h[j]*(x[j]+x[2*m-j]);sr+=h[j]*(y[j]+y[2*m-j]);}
                return {sl+h[m]*x[m],sr+h[m]*y[m]};
            }
            const double wa=-t*(t-1)*(t-2)/6,wb=(t+1)*(t-1)*(t-2)/2,wc=-(t+1)*t*(t-2)/2,wd=(t+1)*t*(t-1)/6;
            for(std::size_t j=0;j<m;++j){const double h=wa*a[j]+wb*b[j]+wc*c[j]+wd*d[j];sl+=h*(x[j]+x[2*m-j]);sr+=h*(y[j]+y[2*m-j]);}
            const double h=wa*a[m]+wb*b[m]+wc*c[m]+wd*d[m];return {sl+h*x[m],sr+h*y[m]};
#else
            double sl=0.,sr=0.;
            // Four independent accumulators allow SIMD without relaxed IEEE semantics.
            std::array<double,4> al{},ar{};std::size_t j=0;
            const auto fold=[&](){for(unsigned k=0;k<4;++k){sl+=al[k];sr+=ar[k];}};
            if(t==0.||t==1.){
                const double* h=t==0.?b:c;
                for(;j+4<=m;j+=4)for(unsigned k=0;k<4;++k){const auto i=j+k;al[k]+=h[i]*(x[i]+x[2*m-i]);ar[k]+=h[i]*(y[i]+y[2*m-i]);}
                fold();for(;j<m;++j){sl+=h[j]*(x[j]+x[2*m-j]);sr+=h[j]*(y[j]+y[2*m-j]);}
                return {sl+h[m]*x[m],sr+h[m]*y[m]};
            }
            const double wa=-t*(t-1)*(t-2)/6,wb=(t+1)*(t-1)*(t-2)/2,wc=-(t+1)*t*(t-2)/2,wd=(t+1)*t*(t-1)/6;
            for(;j+4<=m;j+=4)for(unsigned k=0;k<4;++k){const auto i=j+k;const double h=wa*a[i]+wb*b[i]+wc*c[i]+wd*d[i];al[k]+=h*(x[i]+x[2*m-i]);ar[k]+=h*(y[i]+y[2*m-i]);}
            fold();for(;j<m;++j){const double h=wa*a[j]+wb*b[j]+wc*c[j]+wd*d[j];sl+=h*(x[j]+x[2*m-j]);sr+=h*(y[j]+y[2*m-j]);}
            const double h=wa*a[m]+wb*b[m]+wc*c[m]+wd*d[m];return {sl+h*x[m],sr+h*y[m]};
#endif
        }
    };
    Bank lower,upper;Ramp lo,hi;std::vector<double> l,r;std::size_t half=0,size=0,pos=0;unsigned rampSamples=0;
};
}
