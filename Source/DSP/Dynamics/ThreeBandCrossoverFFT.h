#pragma once
#include "ThreeBandCrossoverReference.h"
#include <complex>
#include <utility>

namespace synthcat::dynamics {
// Single-channel uniform partitioned overlap-add FIR candidate. Prepare is quiescent.
// Packs the two real lowpass outputs into one complex inverse FFT.
class ThreeBandCrossoverFFT {
public:
    using Bands=ThreeBandCrossoverReference::Bands;
    bool prepare(double fs,double lowHz=180.,double highHz=2500.,std::size_t partition=256) {
        if(partition!=128&&partition!=256&&partition!=512)return false;
        ThreeBandCrossoverReference ref;
        if(!ref.prepare(fs,lowHz,highHz))return false;
        ThreeBandCrossoverFFT next;
        next.block=partition;next.n=2*partition;next.delay=ref.latencySamples()+partition;
        const auto half=ref.latencySamples();const auto taps=2*half+1;
        next.parts=(taps+partition-1)/partition;
        next.roots.resize(next.n/2);next.reverse.resize(next.n);
        constexpr double pi=3.141592653589793238462643383279502884;
        for(std::size_t i=0;i<next.roots.size();++i){const double a=-2.*pi*i/next.n;next.roots[i]={std::cos(a),std::sin(a)};}
        for(std::size_t i=1;i<next.n;++i)next.reverse[i]=(next.reverse[i/2]>>1)|((i&1u)?next.n/2:0u);
        next.filters.resize(next.parts*next.n);next.spectra.resize(next.parts*next.n);
        next.work.resize(next.n);next.sum.resize(next.n);next.output.resize(partition);next.overlap.resize(partition);
        next.input.resize(partition);next.dry.resize(next.delay+1);
        for(std::size_t p=0;p<next.parts;++p){
            std::fill(next.work.begin(),next.work.end(),Complex{});
            for(std::size_t j=0;j<partition&&p*partition+j<taps;++j){
                const auto k=p*partition+j;const auto q=std::min(k,2*half-k);
                next.work[j]={ref.lowerHalf()[q],ref.upperHalf()[q]};
            }
            next.fft(next.work,false);
            std::copy(next.work.begin(),next.work.end(),next.filters.begin()+p*next.n);
        }
        next.reset();*this=std::move(next);return true;
    }
    void reset() noexcept {
        std::fill(spectra.begin(),spectra.end(),Complex{});std::fill(output.begin(),output.end(),Complex{});
        std::fill(overlap.begin(),overlap.end(),Complex{});std::fill(dry.begin(),dry.end(),0.);
        std::fill(input.begin(),input.end(),0.);fill=head=dryPos=0;
    }
    std::size_t latencySamples() const noexcept {return delay;}
    std::size_t partitionSamples() const noexcept {return block;}
    Bands process(float sample) noexcept {
        if(!block)return {};
        const double x=std::isfinite(sample)?static_cast<double>(sample):0.;
        dry[dryPos]=x;const auto read=dryPos+1==dry.size()?0:dryPos+1;
        const double delayed=dry[read];dryPos=read;
        const auto y=output[fill];input[fill]=x;
        if(++fill==block){convolve();fill=0;}
        return {y.real(),y.imag()-y.real(),delayed-y.imag()};
    }
    // Caller owns nonoverlapping buffers; invalid calls do not advance state.
    bool processBlock(const float* in,Bands* out,std::size_t count) noexcept {
        if(!block||count>2048||(count&&(!in||!out)))return false;
        for(std::size_t i=0;i<count;++i)out[i]=process(in[i]);
        return true;
    }
private:
    using Complex=std::complex<double>;
    void fft(std::vector<Complex>& x,bool inverse) const noexcept {
        for(std::size_t i=0;i<n;++i)if(i<reverse[i])std::swap(x[i],x[reverse[i]]);
        for(std::size_t len=2;len<=n;len*=2){
            const auto stride=n/len;
            for(std::size_t i=0;i<n;i+=len)for(std::size_t j=0;j<len/2;++j){
                const auto root=roots[j*stride];const auto v=x[i+j+len/2]*(inverse?std::conj(root):root);
                const auto u=x[i+j];x[i+j]=u+v;x[i+j+len/2]=u-v;
            }
        }
        if(inverse)for(auto& v:x)v/=static_cast<double>(n);
    }
    void convolve() noexcept {
        for(std::size_t i=0;i<block;++i){work[i]={input[i],0.};work[i+block]={};}
        fft(work,false);std::copy(work.begin(),work.end(),spectra.begin()+head*n);
        std::fill(sum.begin(),sum.end(),Complex{});
        auto index=head;
        for(std::size_t p=0;p<parts;++p){
            const auto* x=spectra.data()+index*n;const auto* h=filters.data()+p*n;
            for(std::size_t k=0;k<n;++k)sum[k]+=x[k]*h[k];
            index=index==0?parts-1:index-1;
        }
        fft(sum,true);
        for(std::size_t i=0;i<block;++i){output[i]=sum[i]+overlap[i];overlap[i]=sum[i+block];}
        head=head+1==parts?0:head+1;
    }
    std::size_t block=0,n=0,parts=0,delay=0,fill=0,head=0,dryPos=0;
    std::vector<std::size_t> reverse;
    std::vector<Complex> roots,filters,spectra,work,sum,output,overlap;
    std::vector<double> input,dry;
};
} // namespace synthcat::dynamics
