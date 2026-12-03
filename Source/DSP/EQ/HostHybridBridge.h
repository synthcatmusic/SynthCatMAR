#pragma once
#include "PhaseHybridSlotEngine.h"
#include <atomic>
#include <limits>
namespace synthcat::eq {
// Single producer/control owner and single audio owner. Prepare/destruction
// require both stopped. Only control owner constructs or destroys banks.
class HostHybridBridge {
public:
    enum class Submit { accepted, busy, invalid };
    static constexpr unsigned blockCap=256, bankCount=4;
    static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
    bool prepare(double fs,unsigned ch,const AdaptiveHybridConfiguration& cfg,PhaseMode mode=PhaseMode::minimum) noexcept {
        auto p=make(fs,ch,cfg,mode);if(!p)return false;
        for(auto& b:banks)b.reset();
        banks[0]=std::move(p);rate=fs;width=ch;current=0;target=none;age=0;nextRevision=1;
        warm=static_cast<unsigned>(std::llround(fs*.050));fade=std::max(1u,static_cast<unsigned>(std::llround(fs*.020)));
        revision[0]=1;applied.store(1,std::memory_order_relaxed);pending.store(none,std::memory_order_relaxed);
        for(unsigned i=0;i<bankCount;++i)free[i].store(i!=0,std::memory_order_relaxed);
        return true;
    }
    Submit submit(const AdaptiveHybridConfiguration& cfg,PhaseMode mode) noexcept {
        if(!width)return Submit::invalid;
        unsigned id=none;
        for(unsigned i=0;i<bankCount;++i){bool expected=true;if(free[i].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){id=i;break;}}
        if(id==none)return Submit::busy;
        auto p=make(rate,width,cfg,mode);if(!p){release(id);return Submit::invalid;}
        banks[id]=std::move(p);revision[id]=++nextRevision;
        const auto old=pending.exchange(id,std::memory_order_acq_rel);if(old!=none)release(old);
        return Submit::accepted;
    }
    // Audio owner only. Pending banks belong to mailbox/producer; never touch.
    void reset() noexcept {if(!width)return;banks[current]->reset();if(target!=none)banks[target]->reset();age=0;}
    unsigned channels() const noexcept{return width;}
    unsigned appliedRevision() const noexcept{return applied.load(std::memory_order_acquire);}
    unsigned warmFrames() const noexcept{return warm;}
    unsigned fadeIntervals() const noexcept{return fade;}
    static constexpr int latencySamples() noexcept{return 0;}
    bool processBlock(double* l,double* r,std::size_t n,const KeyPair* keys=nullptr) noexcept {
        if(!width||!l||(width==2&&(!r||l==r)))return false;
        for(std::size_t off=0;off<n;){
            unsigned k=static_cast<unsigned>(std::min<std::size_t>(blockCap,n-off));
            auto* a=l+off;auto* b=width==2?r+off:nullptr;const auto* key=keys?keys+off:nullptr;
            if(target==none){target=pending.exchange(none,std::memory_order_acq_rel);age=0;}
            if(target==none){banks[current]->processBlock(a,b,k,key);off+=k;continue;}
            k=std::min(k,warm+fade+1-age);
            std::copy_n(a,k,otherL.data());if(b)std::copy_n(b,k,otherR.data());
            banks[current]->processBlock(a,b,k,key);
            banks[target]->processBlock(otherL.data(),b?otherR.data():nullptr,k,key);
            for(unsigned j=0;j<k;++j,++age){
                if(age<warm)continue;
                const unsigned f=age-warm;
                if(f==0)continue;
                if(f==fade){a[j]=otherL[j];if(b)b[j]=otherR[j];continue;}
                const double t=double(f)/fade,w=t*t*(3.-2.*t);
                a[j]=(1.-w)*a[j]+w*otherL[j];if(b)b[j]=(1.-w)*b[j]+w*otherR[j];
            }
            if(age==warm+fade+1){const auto previous=current;current=target;target=none;age=0;applied.store(revision[current],std::memory_order_release);release(previous);}
            off+=k;
        }return true;
    }
    template<class Reader> bool processFloat(float* const* ch,int count,int n,Reader&& read) noexcept {
        if(!width||count!=static_cast<int>(width)||n<0||!ch||!ch[0]||(width==2&&(!ch[1]||ch[0]==ch[1])))return false;
        for(int off=0;off<n;){const int k=std::min(n-off,static_cast<int>(blockCap));
            for(int j=0;j<k;++j){hostL[j]=ch[0][off+j];if(width==2)hostR[j]=ch[1][off+j];hostKeys[j]=read(off+j);}
            processBlock(hostL.data(),width==2?hostR.data():nullptr,static_cast<unsigned>(k),hostKeys.data());
            for(int j=0;j<k;++j){ch[0][off+j]=toFloat(hostL[j]);if(width==2)ch[1][off+j]=toFloat(hostR[j]);}off+=k;
        }return true;
    }
private:
    static std::unique_ptr<PhaseHybridSlotEngine> make(double fs,unsigned ch,const AdaptiveHybridConfiguration& cfg,PhaseMode mode) noexcept {
        auto p=std::unique_ptr<PhaseHybridSlotEngine>(new(std::nothrow) PhaseHybridSlotEngine);
        if(!p||!p->configure(fs,ch,cfg,mode))return {};
        return p;
    }
    static float toFloat(double x) noexcept {return std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max()?static_cast<float>(x):0.f;}
    static constexpr unsigned none=bankCount;
    void release(unsigned i) noexcept{free[i].store(true,std::memory_order_release);}
    std::array<std::unique_ptr<PhaseHybridSlotEngine>,bankCount> banks{};
    std::array<std::atomic<bool>,bankCount> free{};
    std::array<unsigned,bankCount> revision{};
    std::atomic<unsigned> pending{none},applied{0};
    unsigned nextRevision=0,width=0,warm=0,fade=1,current=0,target=none,age=0;double rate=0.;
    std::array<double,blockCap> hostL{},hostR{},otherL{},otherR{};
    std::array<KeyPair,blockCap> hostKeys{};
};
}
