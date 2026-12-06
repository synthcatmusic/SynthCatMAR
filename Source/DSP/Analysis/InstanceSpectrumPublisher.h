#pragma once
#include "InstanceSpectrumRegistry.h"
#include <algorithm>
#include <atomic>

namespace synthcat::dsp {
inline InstanceSpectrumRegistry& instanceSpectrumRegistry(){
    static InstanceSpectrumRegistry registry;
    return registry;
}
// Peak-amplitude spectrum, not integrated band power. Interpolate in power,
// retain peaks within each logarithmic cell. Mono capture duplicates channels.
inline bool projectInstanceSpectrum(const float* left,const float* right,unsigned n,double fs,
                                    InstanceSpectrumRegistry::Spectrum& out) noexcept {
    if(!left||!right||n<1024||n>32768||(n&(n-1))||!std::isfinite(fs)||fs<8000.||fs>384000.)return false;
    using R=InstanceSpectrumRegistry;
    const auto power=[&](unsigned k){
        const auto p=[](float db){return std::pow(10.,double(std::clamp(std::isfinite(db)?db:-160.f,-160.f,60.f))/10.);};
        return .5*(p(left[k])+p(right[k]));
    };
    out.sampleRate=fs;out.fftSize=n;
    const double half=std::pow(1000.,.5/(R::points-1));
    for(unsigned i=0;i<R::points;++i){
        const double hz=R::frequency(i),b=hz*n/fs;
        if(hz>fs*.5){out.db[i]=-160.f;continue;}
        const unsigned lo=std::min(n/2,unsigned(b)),hi=std::min(n/2,lo+1);
        double peak=power(lo)+(power(hi)-power(lo))*(b-lo);
        const unsigned first=unsigned(std::ceil(b/half)),last=std::min(n/2,unsigned(std::floor(b*half)));
        for(unsigned k=first;k<=last;++k)peak=std::max(peak,power(k));
        out.db[i]=float(std::clamp(10.*std::log10(std::max(1.e-16,peak)),-160.,60.));
    }
    return true;
}
// Audio thread only stamps a block; all registry access belongs to worker
// or quiescent lifecycle thread. One control writer, any number of readers.
class InstanceSpectrumPublisher final {
    using R=InstanceSpectrumRegistry;
public:
    explicit InstanceSpectrumPublisher(R& r):registry(r){}
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free,"audio tag must be lock-free");
    // Group 0 disables sharing. A changed group increments the upper 24-bit
    // generation so queued captures from any previous membership are rejected.
    bool requestGroup(unsigned group) noexcept {
        if(group>R::maxGroup)return false;
        auto old=request.load(std::memory_order_relaxed);
        while((old&255u)!=group){
            const auto next=((old+256u)&0xffffff00u)|group;
            if(request.compare_exchange_weak(old,next,std::memory_order_release,std::memory_order_relaxed))break;
        }
        return true;
    }
    void requestSharing(bool enable) noexcept {
        requestGroup(enable?(requestedGroup()?requestedGroup():1u):0u);
    }
    unsigned requestedGroup() const noexcept{return request.load(std::memory_order_acquire)&255u;}
    bool sharingRequested() const noexcept{return requestedGroup()!=0;}
    std::uint64_t tagForBlock(bool offline) noexcept {
        const auto q=request.load(std::memory_order_acquire);
        if(offline!=wasOffline){audioEpoch+=2u;wasOffline=offline;}
        const auto tag=(std::uint64_t(q)<<32)|audioEpoch|std::uint64_t(!offline);
        if(tag!=audioTag){audioTag=tag;latestTag.store(tag,std::memory_order_release);}
        return tag;
    }
    R::Id identity() const noexcept{return publishedId.load(std::memory_order_acquire);}
    R::GroupView groupView(){
        const auto q=request.load(std::memory_order_acquire);const auto id=identity();
        if(!(q&255u)||!id||publishedRequest.load(std::memory_order_acquire)!=q)return {};
        auto out=registry.readGroup(id,q&255u);
        if(q!=request.load(std::memory_order_acquire)||id!=identity()||publishedRequest.load(std::memory_order_acquire)!=q)return {};
        return out;
    }
    R::Snapshot peers(){return groupView().peers;}
    // Worker only. Poll also while no audio arrives, to retire disabled leases.
    void service(){
        const auto q=request.load(std::memory_order_acquire);
        const auto tag=latestTag.load(std::memory_order_acquire);
        if(lease&&q!=activeRequest)stopWorker();
        const auto group=q&255u;
        if(!group)return;
        if(!lease){
            const auto now=R::Clock::now();if(now<retryAt)return;
            lease=registry.join(group);retryAt=now+std::chrono::milliseconds(250);
            if(!lease)return;
            activeRequest=q;activeTag=0;
            publishedRequest.store(q,std::memory_order_release);
            publishedId.store(lease.id(),std::memory_order_release);
        }
        const auto eligible=(tag>>32)==q&&(tag&1u)?tag:0;
        if(eligible!=activeTag){activeTag=eligible;invalidate();contiguous=0;}
    }
    void observe(std::uint64_t tag,std::uint64_t position) noexcept {
        if(!activeTag||tag!=activeTag){contiguous=0;return;}
        if(!contiguous||position!=nextPosition)contiguous=1;
        else if(contiguous<32768)++contiguous;
        nextPosition=position+1;
    }
    void gap(){if(lease)invalidate();}
    bool frame(const float* l,const float* r,unsigned n,double fs,std::uint64_t end,R::Time now){
        service();
        if(!lease||!activeTag||!epoch||contiguous<n||nextPosition!=end||now<nextPublication)return false;
        R::Spectrum spectrum;
        if(!projectInstanceSpectrum(l,r,n,fs,spectrum))return false;
        // If control or offline status changed during projection, discard.
        if(latestTag.load(std::memory_order_acquire)!=activeTag||request.load(std::memory_order_acquire)!=(activeTag>>32))return false;
        const bool ok=lease.publish(epoch,++sequence,spectrum,now);
        if(ok)nextPublication=now+std::chrono::milliseconds(67);
        return ok;
    }
    // Call after worker join, or from the worker on disable. The audio tag
    // is not modified here; it is owned exclusively by the audio callback.
    void stopWorker(){publishedId.store(0,std::memory_order_release);publishedRequest.store(0,std::memory_order_release);lease.reset();epoch=sequence=activeTag=0;activeRequest=0;contiguous=0;retryAt={};nextPublication={};}
    // Lifecycle only, after callback and worker have stopped.
    void reset(){stopWorker();audioTag=0;audioEpoch=0;wasOffline=false;latestTag.store(0,std::memory_order_release);}
private:
    void invalidate(){epoch=lease.beginStream();sequence=0;nextPublication={};}
    R& registry;
    std::atomic<std::uint32_t> request{0},publishedRequest{0};
    std::atomic<std::uint64_t> latestTag{0},publishedId{0};
    std::uint64_t audioTag=0;std::uint32_t audioEpoch=0;bool wasOffline=false;
    R::Lease lease;std::uint64_t activeTag=0,epoch=0,sequence=0,nextPosition=0;
    unsigned contiguous=0;std::uint32_t activeRequest=0;R::Time nextPublication{},retryAt{};
};
}
