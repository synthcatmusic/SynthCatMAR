#pragma once
#include "ThreeBandCrossoverReference.h"
#include <atomic>
#include <complex>

namespace synthcat::dynamics {
// Research prototype: exact-target bank construction on one non-audio producer,
// bounded three-slot handoff to a single audio consumer. Quiescent prepare/reset.
class ThreeBandCrossoverDynamicFIRStaggered {
    using Complex=std::complex<double>;
    enum State:int {freeSlot, writing, ready, inUse};
    static_assert(std::atomic<int>::is_always_lock_free,"requires lock-free slot state");
    struct Bank {std::atomic<int> state{freeSlot};std::vector<Complex> h;};
    struct Channel {
        std::vector<Complex> history,work;
        std::array<std::vector<Complex>,3> sum;
        std::array<std::vector<Complex>,3> output,overlap;
        std::vector<double> input,dry;
        std::size_t fill=0,head=0,tailPart=1,tailBin=0,tailIndex=0,warm=0;
        bool armed=false;
    };
public:
    using Bands=ThreeBandCrossoverReference::Bands;
    struct Frame{Bands left{},right{};};
    bool prepare(double fs,double low=180.,double high=2500.,std::size_t p=256){
        if(prepared||(p!=128&&p!=256&&p!=512))return false;
        ThreeBandCrossoverReference ref;if(!ref.prepare(fs,low,high))return false;
        block=p;n=2*p;half=ref.latencySamples();delay=half+p;parts=(2*half+1+p-1)/p;ringParts=parts;rate=fs;
        fadeLength=half;roots.resize(n/2);reverse.resize(n);
        constexpr double pi=3.141592653589793238462643383279502884;
        for(std::size_t i=0;i<roots.size();++i){double a=-2.*pi*i/n;roots[i]={std::cos(a),std::sin(a)};}
        for(std::size_t i=1;i<n;++i)reverse[i]=(reverse[i/2]>>1)|((i&1u)?n/2:0u);
        for(auto& b:banks)b.h.resize(parts*n);
        for(auto& c:channels){c.history.resize(ringParts*n);c.work.resize(n);for(auto& x:c.sum)x.resize(n);c.input.resize(p);c.dry.resize(delay+1);for(auto& x:c.output)x.resize(p);for(auto& x:c.overlap)x.resize(p);}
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
        dryPos=fadeAge=0;
        for(auto& c:channels){c.fill=c.head=c.warm=0;c.armed=false;beginTail(c);}
        // Prepend half a partition of silence to R internally, not the audio delay.
        for(std::size_t i=0;i<block/2;++i)advance(channels[1]);
    }
    std::size_t latencySamples()const noexcept{return prepared?delay:0;}
    std::size_t fadeSamples()const noexcept{return fadeLength;}
    Frame process(float l,float r) noexcept {
        if(!prepared)return {};
        const bool fading=next>=0&&channels[0].armed&&channels[1].armed&&channels[0].warm==0&&channels[1].warm==0;
        const double w=fading?std::min(1.,double(fadeAge+1)/fadeLength):0.;
        auto a=sample(channels[0],l,w),b=sample(channels[1],r,w);
        if(fading&&++fadeAge==fadeLength){
            const int old=active;active=next;next=-1;
            for(auto& c:channels){c.armed=false;c.warm=0;}
            banks[old].state.store(freeSlot,std::memory_order_release);
        }
        dryPos=(dryPos+1)%(delay+1);
        // Adopt at L's boundary; both channels arm at their own boundaries.
        if(next<0&&channels[0].fill+1==block)claim();
        for(auto& c:channels)advance(c);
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
        double x=std::isfinite(s)?s:0.;c.input[c.fill]=x;c.dry[dryPos]=x;double d=c.dry[(dryPos+1)%(delay+1)];
        auto v=c.output[active][c.fill];if(w!=0.){auto z=c.output[next][c.fill];v=w==1.?z:v+(z-v)*w;}return {v.real(),v.imag()-v.real(),d-v.imag()};
    }
    void beginTail(Channel& c) noexcept {
        c.tailPart=1;c.tailBin=0;c.tailIndex=(c.head+ringParts-1)%ringParts;
        std::fill(c.sum[active].begin(),c.sum[active].end(),Complex{});
        if(next>=0&&c.armed)std::fill(c.sum[next].begin(),c.sum[next].end(),Complex{});
    }
    void accumulateTail(Channel& c) noexcept {
        auto todo=16*(parts-1);
        while(todo){const auto count=std::min(todo,n-c.tailBin);
            const auto* x=c.history.data()+c.tailIndex*n;const auto* f=banks[active].h.data()+c.tailPart*n;auto* s=c.sum[active].data();
            for(std::size_t j=c.tailBin;j<c.tailBin+count;++j)s[j]+=x[j]*f[j];
            if(next>=0&&c.armed){f=banks[next].h.data()+c.tailPart*n;s=c.sum[next].data();for(std::size_t j=c.tailBin;j<c.tailBin+count;++j)s[j]+=x[j]*f[j];}
            todo-=count;c.tailBin+=count;if(c.tailBin==n){c.tailBin=0;++c.tailPart;c.tailIndex=c.tailIndex==0?ringParts-1:c.tailIndex-1;}}
    }
    void render(Channel& c,int bank) noexcept {
        auto& sum=c.sum[bank];for(std::size_t j=0;j<n;++j)sum[j]+=c.work[j]*banks[bank].h[j];fft(sum,true);
        for(std::size_t j=0;j<block;++j){c.output[bank][j]=sum[j]+c.overlap[bank][j];c.overlap[bank][j]=sum[j+block];}
    }
    void claim() noexcept {
        for(int i=0;i<3;++i){int expected=ready;if(banks[i].state.compare_exchange_strong(expected,inUse,std::memory_order_acquire,std::memory_order_relaxed)){next=i;fadeAge=0;break;}}
    }
    void advance(Channel& c) noexcept {
        if((c.fill+1)%8==0)accumulateTail(c);
        if(++c.fill!=block)return;
        for(std::size_t j=0;j<block;++j){c.work[j]={c.input[j],0.};c.work[j+block]={};}fft(c.work,false);std::copy(c.work.begin(),c.work.end(),c.history.begin()+c.head*n);
        render(c,active);
        if(next>=0){
            if(c.armed){render(c,next);if(c.warm)--c.warm;}
            else {c.armed=true;c.warm=2;std::fill(c.overlap[next].begin(),c.overlap[next].end(),Complex{});}
        }
        c.head=(c.head+1)%ringParts;c.fill=0;beginTail(c);
    }
    std::array<Bank,3> banks;std::array<Channel,2> channels;
    std::vector<Complex> roots;std::vector<std::size_t> reverse;
    double rate=0.;std::size_t block=0,n=0,half=0,delay=0,parts=0,ringParts=0,fadeLength=0,dryPos=0,fadeAge=0;
    int active=0,next=-1;bool prepared=false;
};
}
