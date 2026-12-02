#pragma once
#include "ThreeBandCrossoverTransition.h"
#include <complex>
#include <utility>

namespace synthcat::dynamics {
// Shares the input FFT, history and delay; spreads older-partition MACs across the input block.
// Single processing owner; quiescent prepare.
template<std::size_t Quantum=1>
class ThreeBandCrossoverDistributedEngine {
    static_assert(Quantum==1||Quantum==2||Quantum==4||Quantum==8||Quantum==16, "Quantum must divide all supported partitions");
public:
    using Bands=ThreeBandCrossoverReference::Bands;
    using Anchor=ThreeBandCrossoverTransition::Anchor;
    bool prepare(double fs,Anchor a,Anchor b,std::size_t partition=256,double lowBlend=0.,double highBlend=0.) {
        if(partition!=128&&partition!=256&&partition!=512)return false;
        if(!std::isfinite(lowBlend)||!std::isfinite(highBlend))return false;
        ThreeBandCrossoverReference refs[2];
        if(!refs[0].prepare(fs,a.lowHz,a.highHz)||!refs[1].prepare(fs,b.lowHz,b.highHz))return false;
        const auto& ref=refs[0];
        ThreeBandCrossoverDistributedEngine next;
        next.block=partition;next.n=2*partition;next.delay=ref.latencySamples()+partition;
        const auto half=ref.latencySamples();const auto taps=2*half+1;
        next.parts=(taps+partition-1)/partition;
        next.roots.resize(next.n/2);next.reverse.resize(next.n);
        constexpr double pi=3.141592653589793238462643383279502884;
        for(std::size_t i=0;i<next.roots.size();++i){const double a=-2.*pi*i/next.n;next.roots[i]={std::cos(a),std::sin(a)};}
        for(std::size_t i=1;i<next.n;++i)next.reverse[i]=(next.reverse[i/2]>>1)|((i&1u)?next.n/2:0u);
        next.spectra.resize(next.parts*next.n);next.work.resize(next.n);
        next.input.resize(partition);next.dry.resize(next.delay+1);
        for(std::size_t i=0;i<2;++i){
            auto& bank=next.banks[i];const auto& r=refs[i];
            bank.filters.resize(next.parts*next.n);bank.sum.resize(next.n);
            bank.output.resize(partition);bank.overlap.resize(partition);
            for(std::size_t p=0;p<next.parts;++p){
                std::fill(next.work.begin(),next.work.end(),Complex{});
                for(std::size_t j=0;j<partition&&p*partition+j<taps;++j){
                    const auto k=p*partition+j,q=std::min(k,2*half-k);
                    next.work[j]={r.lowerHalf()[q],r.upperHalf()[q]};
                }
                next.fft(next.work,false);
                std::copy(next.work.begin(),next.work.end(),bank.filters.begin()+p*next.n);
            }
        }
        next.length=static_cast<unsigned>(std::llround(fs*.020));next.setTargets(lowBlend,highBlend);
        next.reset();*this=std::move(next);return true;
    }
    void reset() noexcept {
        std::fill(spectra.begin(),spectra.end(),Complex{});
        for(auto& bank:banks){std::fill(bank.output.begin(),bank.output.end(),Complex{});std::fill(bank.overlap.begin(),bank.overlap.end(),Complex{});}
        std::fill(dry.begin(),dry.end(),0.);low.snap();high.snap();
        std::fill(input.begin(),input.end(),0.);fill=head=dryPos=0;
        beginTail();
    }
    std::size_t latencySamples() const noexcept {return delay;}
    std::size_t partitionSamples() const noexcept {return block;}
    bool setTargets(double l,double h) noexcept {
        if(!length||!std::isfinite(l)||!std::isfinite(h))return false;
        low.set(std::clamp(l,0.,1.),length);high.set(std::clamp(h,0.,1.),length);return true;
    }
    Bands process(float sample) noexcept {
        if(!block)return {};
        const double x=std::isfinite(sample)?static_cast<double>(sample):0.;
        dry[dryPos]=x;const auto read=dryPos+1==dry.size()?0:dryPos+1;
        const double delayed=dry[read];dryPos=read;
        const auto y=banks[0].output[fill],z=banks[1].output[fill];input[fill]=x;
        if((fill+1)%Quantum==0)accumulateTail();
        if(++fill==block){convolve();fill=0;beginTail();}
        const Bands a{y.real(),y.imag()-y.real(),delayed-y.imag()},b{z.real(),z.imag()-z.real(),delayed-z.imag()};
        const double l=low.next(),h=high.next();
        if(l==0.&&h==0.)return a;
        if(l==1.&&h==1.)return b;
        const double lower=blend(a.low,b.low,l),upper=blend(a.low+a.mid,b.low+b.mid,h);
        return {lower,upper-lower,delayed-upper};
    }
    // Caller owns nonoverlapping buffers; invalid calls do not advance state.
    bool processBlock(const float* in,Bands* out,std::size_t count) noexcept {
        if(!block||count>2048||(count&&(!in||!out)))return false;
        for(std::size_t i=0;i<count;++i)out[i]=process(in[i]);
        return true;
    }
private:
    using Complex=std::complex<double>;
    struct Bank {std::vector<Complex> filters,sum,output,overlap;};
    static double blend(double a,double b,double t) noexcept {return t==0.?a:t==1.?b:a+(b-a)*t;}
    struct Ramp {
        double value=0.,target=0.,step=0.;unsigned remaining=0;
        void set(double x,unsigned n) noexcept {if(x!=target){target=x;remaining=n;step=(x-value)/n;}}
        void snap() noexcept {value=target;remaining=0;step=0.;}
        double next() noexcept {if(remaining&&--remaining==0)snap();else if(remaining)value+=step;return value;}
    };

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
    // At block k, X[k-p] for p >= 1 is already known. Process exactly
    // Quantum*2*(parts-1) complex MAC pairs per quantum, in ascending p/bin order.
    void beginTail() noexcept {
        if(!block)return;
        for(auto& bank:banks)std::fill(bank.sum.begin(),bank.sum.end(),Complex{});
        tailPart=1;tailBin=0;tailIndex=head==0?parts-1:head-1;
    }
    void accumulateTail() noexcept {
        auto todo=Quantum*2*(parts-1);
        while(todo){
            const auto count=std::min(todo,n-tailBin);
            const auto* x=spectra.data()+tailIndex*n;
            const auto* h0=banks[0].filters.data()+tailPart*n;
            const auto* h1=banks[1].filters.data()+tailPart*n;
            auto* s0=banks[0].sum.data();auto* s1=banks[1].sum.data();
            for(std::size_t k=tailBin;k<tailBin+count;++k){const auto v=x[k];s0[k]+=v*h0[k];s1[k]+=v*h1[k];}
            todo-=count;tailBin+=count;
            if(tailBin==n){tailBin=0;++tailPart;tailIndex=tailIndex==0?parts-1:tailIndex-1;}
        }
    }
    void convolve() noexcept {
        for(std::size_t i=0;i<block;++i){work[i]={input[i],0.};work[i+block]={};}
        fft(work,false);std::copy(work.begin(),work.end(),spectra.begin()+head*n);
        // p=0 needs the newly completed input block. Add it last; the
        // summation order differs from Shared only by this cyclic shift.
        for(auto& bank:banks)for(std::size_t k=0;k<n;++k)bank.sum[k]+=work[k]*bank.filters[k];
        for(auto& bank:banks){
            fft(bank.sum,true);
            for(std::size_t i=0;i<block;++i){bank.output[i]=bank.sum[i]+bank.overlap[i];bank.overlap[i]=bank.sum[i+block];}
        }
        head=head+1==parts?0:head+1;
    }
    std::size_t block=0,n=0,parts=0,delay=0,fill=0,head=0,dryPos=0;
    std::size_t tailPart=1,tailBin=0,tailIndex=0;
    std::vector<std::size_t> reverse;
    std::vector<Complex> roots,spectra,work;
    std::array<Bank,2> banks;
    unsigned length=0;Ramp low,high;
    std::vector<double> input,dry;
};
using ThreeBandCrossoverDistributed=ThreeBandCrossoverDistributedEngine<1>;
using ThreeBandCrossoverDistributed8=ThreeBandCrossoverDistributedEngine<8>;
} // namespace synthcat::dynamics
