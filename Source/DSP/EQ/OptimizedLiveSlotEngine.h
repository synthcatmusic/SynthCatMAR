#pragma once
#include "OptimizedSlotEngine.h"
#include <atomic>

namespace synthcat::eq {
// Single producer (control/worker), single consumer (audio). prepare and
// destruction require both stopped. No calls to prepare/submit on audio thread.
// Four fixed banks: current, warming/fading target, pending, producer spare.
// A pending update can be superseded, but a started transition always finishes.
template<class BankEngine=StaticSlotEngine,bool Planar=false>
class OptimizedLiveSlotEngineT {
public:
    enum class Submit { accepted, unchanged, invalid, busy };
    static constexpr unsigned bankCount=4;
    static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<bool>::is_always_lock_free,
                  "Live EQ requires lock-free index and ownership atomics");
    bool prepare(double fs,unsigned channels,const SlotConfiguration& cfg,
                 double warmMs=50.,double fadeMs=20.) noexcept {
        if(!std::isfinite(warmMs)||warmMs<0.||warmMs>1000.||
           !std::isfinite(fadeMs)||fadeMs<=0.||fadeMs>1000.)return false;
        if(!banks[0].configure(fs,channels,cfg))return false;
        rate=fs;width=channels;lastSubmitted=cfg;
        warmSamples=static_cast<unsigned>(std::llround(fs*warmMs/1000.));
        fadeSamples=std::max(1u,static_cast<unsigned>(std::llround(fs*fadeMs/1000.)));
        current=0;target=none;age=0;pending.store(none,std::memory_order_relaxed);
        for(unsigned i=0;i<bankCount;++i)free[i].store(i!=0,std::memory_order_relaxed);
        return true;
    }
    Submit submit(const SlotConfiguration& cfg) noexcept {
        if(rate==0.)return Submit::invalid;
        if(equal(cfg,lastSubmitted))return Submit::unchanged;
        unsigned slot=none;
        for(unsigned i=0;i<bankCount;++i){
            bool expected=true;
            if(free[i].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){slot=i;break;}
        }
        if(slot==none)return Submit::busy;
        if(!banks[slot].configure(rate,width,cfg)){release(slot);return Submit::invalid;}
        // Publish fully constructed state; an exchange uniquely transfers
        // ownership of the old pending bank to this thread OR the consumer.
        const auto superseded=pending.exchange(slot,std::memory_order_acq_rel);
        if(superseded!=none)release(superseded);
        lastSubmitted=cfg;
        return Submit::accepted;
    }
    StereoFrame process(StereoFrame x) noexcept {
        if(rate==0.)return x;
        if(target==none && pending.load(std::memory_order_acquire)!=none){
            target=pending.exchange(none,std::memory_order_acq_rel);age=0;
            if(target!=none)prefix=banks[current].commonPrefix(banks[target]);
        }
        if(target==none)return banks[current].process(x);
        auto& old=banks[current];auto& next=banks[target];
        const auto shared=old.processRange(old.sanitize(x),0,prefix);
        const auto a=old.processRange(shared,prefix,old.activeSlots());
        const auto b=next.processRange(shared,prefix,next.activeSlots());
        // Warm target on real programme while old bank stays audible. Both
        // histories advance on each sample, including the exact fade endpoints.
        if(age<warmSamples){++age;return a;}
        const auto n=age-warmSamples;
        if(n==fadeSamples){const auto previous=current;next.adoptPrefix(old,prefix);current=target;target=none;age=0;release(previous);return b;}
        ++age;
        if(n==0 || (prefix==old.activeSlots()&&prefix==next.activeSlots()))return a;
        const double t=static_cast<double>(n)/fadeSamples;
        // Cubic smoothstep: zero derivative at both ends,
        // unity sum; avoids gain increase for identical signals.
        const double w=t*t*(3.-2.*t);
        StereoFrame y{(1.-w)*a.left+w*b.left,(1.-w)*a.right+w*b.right};
        if(!std::isfinite(y.left))y.left=0.;
        if(!std::isfinite(y.right))y.right=0.;
        return y;
    }
    bool processBlock(double* left,double* right,std::size_t n) noexcept {
        if(rate==0.||!left||(width==2&&(!right||left==right)))return false;
        if constexpr(Planar) {
            // Poll the mailbox at each chunk boundary; no more than 256 samples
            // of additional control observation delay. Split exactly at commit.
            constexpr unsigned cap=256;
            std::array<double,cap> bl,br;
            for(std::size_t off=0;off<n;){
                if(target==none&&pending.load(std::memory_order_acquire)!=none){target=pending.exchange(none,std::memory_order_acq_rel);age=0;if(target!=none)prefix=banks[current].commonPrefix(banks[target]);}
                unsigned k=static_cast<unsigned>(std::min<std::size_t>(cap,n-off));
                auto* l=left+off;auto* r=width==2?right+off:nullptr;
                auto& old=banks[current];old.sanitizePlanar(l,r,k);
                if(target==none){old.processPlanarRange(l,r,k,0,old.activeSlots());off+=k;continue;}
                k=std::min(k,warmSamples+fadeSamples+1-age);
                auto& next=banks[target];old.processPlanarRange(l,r,k,0,prefix);
                std::copy_n(l,k,bl.data());if(width==2)std::copy_n(r,k,br.data());
                old.processPlanarRange(l,r,k,prefix,old.activeSlots());next.processPlanarRange(bl.data(),width==2?br.data():nullptr,k,prefix,next.activeSlots());
                for(unsigned i=0;i<k;++i,++age){
                    if(age<warmSamples)continue;
                    const unsigned j=age-warmSamples;
                    if(j==fadeSamples){l[i]=bl[i];if(width==2)r[i]=br[i];continue;}
                    if(j==0||(prefix==old.activeSlots()&&prefix==next.activeSlots()))continue;
                    const double t=double(j)/fadeSamples,w=t*t*(3.-2.*t);
                    l[i]=(1.-w)*l[i]+w*bl[i];if(!std::isfinite(l[i]))l[i]=0.;
                    if(width==2){r[i]=(1.-w)*r[i]+w*br[i];if(!std::isfinite(r[i]))r[i]=0.;}
                }
                if(age==warmSamples+fadeSamples+1){const auto previous=current;next.adoptPrefix(old,prefix);current=target;target=none;age=0;release(previous);}
                off+=k;
            }
        }else for(std::size_t i=0;i<n;++i){auto y=process({left[i],width==2?right[i]:0.});left[i]=y.left;if(width==2)right[i]=y.right;}
        return true;
    }
    // These are immutable between stopped prepare calls.
    unsigned warmupFrames() const noexcept{return warmSamples;}
    unsigned fadeIntervals() const noexcept{return fadeSamples;}
private:
    static constexpr unsigned none=bankCount;
    void release(unsigned i) noexcept {free[i].store(true,std::memory_order_release);}
    static bool equal(const SlotConfiguration& a,const SlotConfiguration& b) noexcept {
        if(a.order!=b.order)return false;
        for(unsigned i=0;i<slotCount;++i){const auto& x=a.slots[i];const auto& y=b.slots[i];
            if(x.enabled!=y.enabled||x.shape!=y.shape||x.placement!=y.placement||x.hz!=y.hz||
               x.gainDb!=y.gainDb||x.q!=y.q||x.shelfSlope!=y.shelfSlope||x.order!=y.order)return false;}
        return true;
    }
    std::array<BankEngine,bankCount> banks{};
    std::array<std::atomic<bool>,bankCount> free{};
    std::atomic<unsigned> pending{none};
    SlotConfiguration lastSubmitted{}; // producer only after prepare
    double rate=0.;unsigned width=0,warmSamples=0,fadeSamples=1;
    unsigned current=0,target=none,age=0,prefix=0; // consumer only after prepare
};
using OptimizedLiveSlotEngine=OptimizedLiveSlotEngineT<StaticSlotEngine>;
using PackedLiveSlotEngine=OptimizedLiveSlotEngineT<OptimizedSlotEngine>;
}
