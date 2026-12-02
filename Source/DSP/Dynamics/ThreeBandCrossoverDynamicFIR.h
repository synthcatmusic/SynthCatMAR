#pragma once
#include "ThreeBandCrossoverReference.h"
#include <atomic>
#include <complex>

namespace synthcat::dynamics {
// Research prototype: exact-target bank construction on one non-audio producer,
// bounded three-slot handoff to a single audio consumer. Quiescent prepare/reset.
class ThreeBandCrossoverDynamicFIR {
    using Complex=std::complex<double>;
    enum State:int {freeSlot, writing, ready, inUse};
    static_assert(std::atomic<int>::is_always_lock_free,"requires lock-free slot state");
    struct Bank {std::atomic<int> state{freeSlot};std::vector<Complex> h;};
    struct Channel {
        std::vector<Complex> history,work,sum;
        std::array<std::vector<Complex>,3> output,overlap;
        std::vector<double> input,dry;
    };
public:
    using Bands=ThreeBandCrossoverReference::Bands;
    struct Frame{Bands left{},right{};};
    bool prepare(double fs,double low=180.,double high=2500.,std::size_t p=256){
        if(prepared||(p!=128&&p!=256&&p!=512))return false;
        ThreeBandCrossoverReference ref;if(!ref.prepare(fs,low,high))return false;
        block=p;n=2*p;half=ref.latencySamples();delay=half+p;parts=(2*half+1+p-1)/p;ringParts=parts+1;rate=fs;
        fadeLength=half;roots.resize(n/2);reverse.resize(n);
        constexpr double pi=3.141592653589793238462643383279502884;
        for(std::size_t i=0;i<roots.size();++i){double a=-2.*pi*i/n;roots[i]={std::cos(a),std::sin(a)};}
        for(std::size_t i=1;i<n;++i)reverse[i]=(reverse[i/2]>>1)|((i&1u)?n/2:0u);
        for(auto& b:banks)b.h.resize(parts*n);
        for(auto& c:channels){c.history.resize(ringParts*n);c.work.resize(n);c.sum.resize(n);c.input.resize(p);c.dry.resize(delay+1);for(auto& x:c.output)x.resize(p);for(auto& x:c.overlap)x.resize(p);}
        makeBank(banks[0],ref);banks[0].state.store(inUse,std::memory_order_relaxed);active=0;prepared=true;reset();return true;
    }
    // Single producer ONLY. False = invalid/busy, caller can coalesce and retry later.
    // No FFT design, allocation, destruction or locks in process().
    bool submit(double low,double high){
        if(!prepared)return false;
        if(!std::isfinite(low)||!std::isfinite(high)||low<150.||low>800.||high<1500.||high>8000.)return false;
        // At most one ready request, preserving order; no overwrite of a pending bank.
        for(auto& b:banks)if(b.state.load(std::memory_order_acquire)==ready)return false;
        for(auto& b:banks){int expected=freeSlot;if(!b.state.compare_exchange_strong(expected,writing,std::memory_order_acquire,std::memory_order_relaxed))continue;
            try{ThreeBandCrossoverReference ref;if(!ref.prepare(rate,low,high)){b.state.store(freeSlot,std::memory_order_release);return false;}makeBank(b,ref);}catch(...){b.state.store(freeSlot,std::memory_order_release);throw;}
            b.state.store(ready,std::memory_order_release);return true;
        }return false;
    }
    // Quiescent only (including producer). Retain active bank; discard pending/transition.
    void reset() noexcept {
        if(!prepared)return;
        if(next>=0){active=next;next=-1;}
        for(int i=0;i<3;++i)banks[i].state.store(i==active?inUse:freeSlot,std::memory_order_relaxed);
        for(auto& c:channels){std::fill(c.history.begin(),c.history.end(),Complex{});std::fill(c.input.begin(),c.input.end(),0.);std::fill(c.dry.begin(),c.dry.end(),0.);for(auto& v:c.output)std::fill(v.begin(),v.end(),Complex{});for(auto& v:c.overlap)std::fill(v.begin(),v.end(),Complex{});}
        fill=head=dryPos=fadeAge=0;
    }
    std::size_t latencySamples()const noexcept{return prepared?delay:0;}
    std::size_t fadeSamples()const noexcept{return fadeLength;}
    Frame process(float l,float r) noexcept {
        if(!prepared)return {};
        const double w=next<0?0.:std::min(1.,double(fadeAge+1)/fadeLength);
        auto a=sample(channels[0],l,w),b=sample(channels[1],r,w);
        if(next>=0&&fadeAge<fadeLength)++fadeAge;
        dryPos=(dryPos+1)% (delay+1);
        if(++fill==block){boundary();fill=0;}
        return {a,b};
    }
private:
    void fft(std::vector<Complex>& x,bool inv)const noexcept{
        for(std::size_t i=0;i<n;++i)if(i<reverse[i])std::swap(x[i],x[reverse[i]]);
        for(std::size_t len=2;len<=n;len*=2){auto stride=n/len;for(std::size_t i=0;i<n;i+=len)for(std::size_t j=0;j<len/2;++j){auto root=roots[j*stride],v=x[i+j+len/2]*(inv?std::conj(root):root),u=x[i+j];x[i+j]=u+v;x[i+j+len/2]=u-v;}}
        if(inv)for(auto& v:x)v/=double(n);
    }
    void makeBank(Bank& b,const ThreeBandCrossoverReference& ref)const{
        std::vector<Complex> tmp(n);
        for(std::size_t p=0;p<parts;++p){std::fill(tmp.begin(),tmp.end(),Complex{});for(std::size_t j=0;j<block&&p*block+j<=2*half;++j){auto k=p*block+j,q=std::min(k,2*half-k);tmp[j]={ref.lowerHalf()[q],ref.upperHalf()[q]};}fft(tmp,false);std::copy(tmp.begin(),tmp.end(),b.h.begin()+p*n);}
    }
    Bands sample(Channel& c,float s,double w) noexcept{
        double x=std::isfinite(s)?s:0.;c.input[fill]=x;c.dry[dryPos]=x;double d=c.dry[(dryPos+1)%(delay+1)];
        auto v=c.output[active][fill];if(next>=0){auto z=c.output[next][fill];v=w==1.?z:v+(z-v)*w;}return {v.real(),v.imag()-v.real(),d-v.imag()};
    }
    void convolution(Channel& c,int bank,std::size_t h) noexcept{
        std::fill(c.sum.begin(),c.sum.end(),Complex{});
        for(std::size_t p=0;p<parts;++p){auto idx=(h+ringParts-p)%ringParts;const auto* x=c.history.data()+idx*n;const auto* f=banks[bank].h.data()+p*n;for(std::size_t j=0;j<n;++j)c.sum[j]+=x[j]*f[j];}fft(c.sum,true);
    }
    void render(Channel& c,int bank) noexcept{
        convolution(c,bank,head);for(std::size_t j=0;j<block;++j){c.output[bank][j]=c.sum[j]+c.overlap[bank][j];c.overlap[bank][j]=c.sum[j+block];}
    }
    void boundary() noexcept{
        if(next>=0&&fadeAge>=fadeLength){int old=active;active=next;next=-1;banks[old].state.store(freeSlot,std::memory_order_release);}
        bool adopted=false;
        if(next<0)for(int i=0;i<3;++i){int expected=ready;if(banks[i].state.compare_exchange_strong(expected,inUse,std::memory_order_acquire,std::memory_order_relaxed)){next=i;fadeAge=0;adopted=true;break;}}
        for(auto& c:channels){for(std::size_t j=0;j<block;++j){c.work[j]={c.input[j],0.};c.work[j+block]={};}fft(c.work,false);std::copy(c.work.begin(),c.work.end(),c.history.begin()+head*n);
            // Recompute previous block's second half with the new bank; the extra
            // history partition makes this exact even after a long nonzero past.
            if(adopted){convolution(c,next,(head+ringParts-1)%ringParts);for(std::size_t j=0;j<block;++j)c.overlap[next][j]=c.sum[j+block];}
            render(c,active);if(next>=0)render(c,next);
        }
        head=(head+1)%ringParts;
    }
    std::array<Bank,3> banks;std::array<Channel,2> channels;
    std::vector<Complex> roots;std::vector<std::size_t> reverse;
    double rate=0.;std::size_t block=0,n=0,half=0,delay=0,parts=0,ringParts=0,fadeLength=0,fill=0,head=0,dryPos=0,fadeAge=0;
    int active=0,next=-1;bool prepared=false;
};
}
