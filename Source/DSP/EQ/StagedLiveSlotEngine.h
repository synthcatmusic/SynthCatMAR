#pragma once
#include "BlockLiveSlotEngine.h"
namespace synthcat::eq {
// Candidate: same-order edits crossfade per slot, in bounded-size groups.
// This is intentionally NOT equivalent to a whole-bank crossfade during
// transition. Reorders use whole-bank fade; no intermediate order imposed.
// SPSC ownership contract as in OptimizedLiveSlotEngineT. Stopped prepare only.
class StagedLiveSlotEngine {
public:
    using Submit=BlockLiveSlotEngine::Submit;
    static constexpr unsigned bankCount=4, none=bankCount, cap=256;
    static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
    bool prepare(double fs,unsigned channels,const SlotConfiguration& cfg,double warmMs=50.,double fadeMs=20.,unsigned groupSize=4) noexcept {
        if(!std::isfinite(warmMs)||warmMs<0.||warmMs>1000.||!std::isfinite(fadeMs)||fadeMs<=0.||fadeMs>1000.||groupSize<1||groupSize>slotCount)return false;
        if(!banks[0].configure(fs,channels,cfg))return false;
        rate=fs;width=channels;last=cfg;limit=groupSize;
        warm=static_cast<unsigned>(std::llround(fs*warmMs/1000.));fade=std::max(1u,static_cast<unsigned>(std::llround(fs*fadeMs/1000.)));
        current=0;target=none;age=first=count=prefix=0;reorder=false;
        pending.store(none,std::memory_order_relaxed);
        for(unsigned i=0;i<bankCount;++i)free[i].store(i!=0,std::memory_order_relaxed);
        return true;
    }
    Submit submit(const SlotConfiguration& cfg) noexcept {
        if(rate==0.)return Submit::invalid;
        if(equal(cfg,last))return Submit::unchanged;
        unsigned slot=none;
        for(unsigned i=0;i<bankCount;++i){bool expected=true;if(free[i].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){slot=i;break;}}
        if(slot==none)return Submit::busy;
        if(!banks[slot].configure(rate,width,cfg)){release(slot);return Submit::invalid;}
        const auto old=pending.exchange(slot,std::memory_order_acq_rel);if(old!=none)release(old);
        last=cfg;return Submit::accepted;
    }
    bool processBlock(double* left,double* right,std::size_t n) noexcept {
        if(rate==0.||!left||(width==2&&(!right||left==right)))return false;
        std::array<double,cap> bl,br,weights;
        for(std::size_t off=0;off<n;){
            if(target==none)start();
            unsigned k=static_cast<unsigned>(std::min<std::size_t>(cap,n-off));
            auto* l=left+off;auto* r=width==2?right+off:nullptr;
            auto& old=banks[current];
            if(target==none){old.sanitizePlanar(l,r,k);old.processPlanarRange(l,r,k,0,old.activeSlots());off+=k;continue;}
            auto& next=banks[target];
            k=std::min(k,warm+fade+1-age);old.sanitizePlanar(l,r,k);
            for(unsigned i=0;i<k;++i){const auto j=age+i;if(j<=warm)weights[i]=0.;else if(j>=warm+fade)weights[i]=1.;else{const double t=double(j-warm)/fade;weights[i]=t*t*(3.-2.*t);}}
            auto copy=[&]{std::copy_n(l,k,bl.data());if(r)std::copy_n(r,k,br.data());};
            auto mix=[&]{for(unsigned i=0;i<k;++i){const auto w=weights[i];if(w==0.)continue;if(w==1.){l[i]=bl[i];if(r)r[i]=br[i];continue;}l[i]=(1.-w)*l[i]+w*bl[i];if(!std::isfinite(l[i]))l[i]=0.;if(r){r[i]=(1.-w)*r[i]+w*br[i];if(!std::isfinite(r[i]))r[i]=0.;}}};
            if(reorder){old.processPlanarRange(l,r,k,0,prefix);copy();old.processPlanarRange(l,r,k,prefix,old.activeSlots());next.processPlanarRange(bl.data(),r?br.data():nullptr,k,prefix,next.activeSlots());mix();}
            else {
                const unsigned end=std::min(first+limit,count);
                for(auto id:old.settings().order){const unsigned rank=ranks[id];
                    if(rank==slotCount||rank>=end)old.processPlanarSlot(l,r,k,id);
                    else if(rank<first)next.processPlanarSlot(l,r,k,id);
                    else {copy();old.processPlanarSlot(l,r,k,id);next.processPlanarSlot(bl.data(),r?br.data():nullptr,k,id);mix();}
                }
            }
            age+=k;off+=k;
            if(age==warm+fade+1){age=0;if(reorder){next.adoptPrefix(old,prefix);commit();}
                else {first=std::min(first+limit,count);if(first==count){adoptUnchanged();commit();}}}
        }return true;
    }
    unsigned warmupFrames() const noexcept{return warm;}
    unsigned fadeIntervals() const noexcept{return fade;}
    unsigned groupLimit() const noexcept{return limit;}
private:
    static bool same(const SlotSettings& a,const SlotSettings& b) noexcept {return a.enabled==b.enabled&&a.shape==b.shape&&a.placement==b.placement&&a.hz==b.hz&&a.gainDb==b.gainDb&&a.q==b.q&&a.shelfSlope==b.shelfSlope&&a.order==b.order;}
    static bool equal(const SlotConfiguration& a,const SlotConfiguration& b) noexcept {if(a.order!=b.order)return false;for(unsigned i=0;i<slotCount;++i)if(!same(a.slots[i],b.slots[i]))return false;return true;}
    void release(unsigned i) noexcept{free[i].store(true,std::memory_order_release);}
    void commit() noexcept {const auto prev=current;current=target;target=none;age=0;release(prev);}
    void adoptUnchanged() noexcept {auto& old=banks[current];auto& next=banks[target];for(unsigned id=0;id<slotCount;++id)if(ranks[id]==slotCount&&old.slotActive(id))next.adoptSlot(old,id);}
    void start() noexcept {
        if(pending.load(std::memory_order_acquire)==none)return;
        target=pending.exchange(none,std::memory_order_acq_rel);if(target==none)return;
        auto& old=banks[current];auto& next=banks[target];age=first=count=0;
        reorder=old.settings().order!=next.settings().order;
        if(reorder){prefix=old.commonPrefix(next);return;}
        ranks.fill(slotCount);
        for(auto id:old.settings().order){if((old.slotActive(id)||next.slotActive(id))&&!same(old.settings().slots[id],next.settings().slots[id]))ranks[id]=count++;}
        if(count==0){adoptUnchanged();commit();}
    }
    std::array<BlockSlotEngine,bankCount> banks{};
    std::array<std::atomic<bool>,bankCount> free{};
    std::atomic<unsigned> pending{none};
    SlotConfiguration last{};
    std::array<unsigned,slotCount> ranks{};
    double rate=0.;unsigned width=0,limit=4,warm=0,fade=1,current=0,target=none,age=0,first=0,count=0,prefix=0;
    bool reorder=false;
};
}
