#pragma once
#include "InteractiveMinimumEQBridge.h"
#include "InteractiveHybridEQBridge.h"
#include "EQDisplayTelemetry.h"

namespace synthcat::eq {
// 8.9d.4: single producer / single audio owner, stopped prepare/destruction.
// Producer's latest bank is always pending, target or current until the
// producer replaces it. Only that bank may receive incremental requests.
// Retired banks are destroyed by the producer, never by the audio owner.
class AutomaticEQBridge {
public:
    enum class Kind : unsigned { none, staticIncremental, hybridIncremental, fixed };
    enum class Submit { staticIncremental, hybridIncremental, structural, busy, invalid, needsPrepare };
    struct BankStatus { std::uint64_t revision=0; Kind kind=Kind::none; };
    static constexpr unsigned maxBudget=LiveFixedLatencyEQBridge::maxBudget;
    static constexpr unsigned blockCap=64, bankCount=4;
private:
    struct Bank {
        Kind kind=Kind::none;
        HostEQMode mode=HostEQMode::minimum;
        std::unique_ptr<InteractiveMinimumEQBridge> minimum;
        std::unique_ptr<InteractiveHybridEQBridge> hybrid;
        std::unique_ptr<FixedLatencyEQBridge> fixed;
        std::array<std::vector<float>,2> padding;
        unsigned width=0,delay=0,cursor=0;
        std::array<unsigned,slotCount> nodeLane{};
        std::uint64_t revision=0;
        bool prepare(double fs,unsigned ch,unsigned budget,const FixedEQConfiguration& c) {
            width=ch;mode=c.mode;nodeLane=c.spectralNodeLane;
            if(c.mode==HostEQMode::minimum&&!c.spectralEnabled){
                minimum=std::make_unique<InteractiveMinimumEQBridge>();
                if(minimum->prepare(fs,ch,budget,c)){kind=Kind::staticIncremental;return true;}
                minimum.reset();
                hybrid=std::make_unique<InteractiveHybridEQBridge>();
                if(hybrid->prepare(fs,ch,budget,c,true)||hybrid->prepare(fs,ch,budget,c)){kind=Kind::hybridIncremental;return true;}
                hybrid.reset();
                // Do not silently downgrade an invalid minimum configuration.
                return false;
            }
            fixed=std::make_unique<FixedLatencyEQBridge>();
            if(!fixed->prepare(fs,ch,c)||fixed->latencySamples()>budget)return false;
            kind=Kind::fixed;delay=budget-fixed->latencySamples();
            for(unsigned i=0;i<ch;++i)padding[i].assign(delay,0.f);
            return true;
        }
        Submit incremental(const FixedEQConfiguration& c) noexcept {
            if(minimum){using S=InteractiveMinimumEQBridge::Submit;switch(minimum->submit(c)){
                case S::accepted:return Submit::staticIncremental;case S::busy:return Submit::busy;
                case S::invalid:return Submit::invalid;case S::structural:return Submit::structural;}}
            if(hybrid){using S=InteractiveHybridEQBridge::Submit;switch(hybrid->submit(c)){
                case S::accepted:return Submit::hybridIncremental;case S::busy:return Submit::busy;
                case S::invalid:return Submit::invalid;case S::structural:return Submit::structural;}}
            return Submit::structural;
        }
        void reset() noexcept {
            if(minimum)minimum->reset();
            if(hybrid)hybrid->reset();
            if(fixed)fixed->reset();
            cursor=0;for(auto& p:padding)std::fill(p.begin(),p.end(),0.f);
        }
        template<class Reader> void process(float* const* p,int n,Reader&& read) noexcept {
            if(minimum){minimum->process(p,static_cast<int>(width),n);return;}
            if(hybrid){hybrid->processFloat(p,static_cast<int>(width),n,read);return;}
            fixed->processFloat(p,static_cast<int>(width),n,read);
            if(delay)for(int i=0;i<n;++i){for(unsigned c=0;c<width;++c)std::swap(p[c][i],padding[c][cursor]);if(++cursor==delay)cursor=0;}
        }
        std::uint64_t status() const noexcept {return (revision<<2)|static_cast<unsigned>(kind);}
    };
    static constexpr unsigned none=bankCount;
    std::array<std::unique_ptr<Bank>,bankCount> banks{};
    std::array<std::atomic<bool>,bankCount> free{};
    std::atomic<unsigned> pending{none};
    std::atomic<std::uint64_t> active{0},requested{0};
    unsigned latest=0; // control owner only
    std::uint64_t nextRevision=0;
    unsigned width=0,budget=0,current=0,target=none,age=0,warm=0,fade=1;
    double rate=0.;
    std::array<std::array<float,blockCap>,2> scratch{};
    EQDisplayMailbox display;
    std::atomic<unsigned> detailSlot{slotCount}; // UI requests, audio maps slot to lane
    std::uint64_t clock=0;
    unsigned displayInterval=1, displayElapsed=0;
    void publishDisplay() noexcept {
        const auto& b=*banks[current];
        display.publish([&](EQDisplaySnapshot& d) noexcept {
            d.sampleClock=clock;d.bankRevision=b.revision;d.targetRevision=target==none?0:banks[target]->revision;
            d.kind=static_cast<unsigned>(b.kind);d.mode=b.mode;d.channels=width;d.latency=budget;d.sampleRate=rate;
            d.incrementalRevision=b.minimum?b.minimum->adoptedRevision():b.hybrid?b.hybrid->adoptedRevision():b.fixed?b.fixed->incrementalRevision():0;
            for(unsigned i=0;i<slotCount;++i)d.dynamic[i]=b.hybrid?b.hybrid->reading(i):b.fixed?b.fixed->reading(i):AdaptiveHybridReading{};
            auto& sp=d.spectral;sp.frames=0;sp.bins=0;sp.channels=0;sp.bandPeak.fill(0.f);sp.effective.fill(KeySource::internal);
            d.spectralNodePeak.fill(0.f);d.spectralNodeSource.fill(KeySource::internal);d.spectralNodeActive.fill(false);d.spectralDetailSlot=slotCount;
            if(const auto* e=b.fixed?b.fixed->spectralEngine():nullptr){
                sp.frames=e->frameCount();sp.channels=e->channels();sp.bins=e->fftSize()/2+1;
                const auto& t=e->telemetry();
                for(unsigned i=0;i<slotCount;++i){sp.bandPeak[i]=static_cast<float>(t.peak(i));sp.effective[i]=t.effectiveSource(i);}
                for(unsigned i=0;i<slotCount;++i){const auto lane=b.nodeLane[i];if(lane>=slotCount)continue;
                    d.spectralNodeActive[i]=true;d.spectralNodePeak[i]=static_cast<float>(t.peak(lane));d.spectralNodeSource[i]=t.effectiveSource(lane);
                    sp.bandPeak[lane]=0.f;sp.effective[lane]=KeySource::internal;
                }
                for(unsigned c=0;c<sp.channels;++c)for(unsigned k=0;k<sp.bins;++k)sp.attenuation[c][k]=static_cast<float>(t.attenuation(c,k));
                const auto slot=detailSlot.load(std::memory_order_relaxed);
                if(slot<slotCount&&d.spectralNodeActive[slot]&&sp.frames&&t.nodeLane==b.nodeLane[slot]&&sp.bins<=d.spectralDetail.size()&&t.nodeCuts.size()==sp.bins){
                    d.spectralDetailSlot=slot;std::copy_n(t.nodeCuts.data(),sp.bins,d.spectralDetail.data());
                }
            }
        });
    }
    void advanceDisplay(unsigned n) noexcept {
        clock+=n;displayElapsed+=n;
        if(displayElapsed>=displayInterval){displayElapsed%=displayInterval;publishDisplay();}
    }
    static std::unique_ptr<Bank> make(double fs,unsigned ch,unsigned budget,const FixedEQConfiguration& c) noexcept {
        try{auto p=std::make_unique<Bank>();if(p->prepare(fs,ch,budget,c))return p;}catch(...){}return {};
    }
    void release(unsigned i) noexcept {free[i].store(true,std::memory_order_release);}
    static BankStatus decode(std::uint64_t s) noexcept {return {s>>2,static_cast<Kind>(s&3u)};}
public:
    static_assert(std::atomic<unsigned>::is_always_lock_free&&std::atomic<bool>::is_always_lock_free&&std::atomic<std::uint64_t>::is_always_lock_free);
    bool prepare(double fs,unsigned ch,unsigned reserved,const FixedEQConfiguration& c) noexcept {
        unsigned d=0;if(!std::isfinite(fs)||fs<8000.||fs>384000.||(ch!=1&&ch!=2)||reserved>maxBudget||!LiveFixedLatencyEQBridge::requiredLatency(c,d)||d>reserved)return false;
        auto p=make(fs,ch,reserved,c);if(!p)return false;
        for(auto& b:banks)b.reset();
        p->revision=1;banks[0]=std::move(p);latest=current=0;target=none;age=0;nextRevision=1;
        rate=fs;width=ch;budget=reserved;warm=2*budget+static_cast<unsigned>(std::llround(fs*.050));
        fade=std::max(1u,static_cast<unsigned>(std::llround(fs*.020)));
        pending.store(none,std::memory_order_relaxed);for(unsigned i=0;i<bankCount;++i)free[i].store(i!=0,std::memory_order_relaxed);
        active.store(banks[0]->status(),std::memory_order_relaxed);requested.store(banks[0]->status(),std::memory_order_relaxed);clock=0;displayElapsed=0;displayInterval=std::max(1u,static_cast<unsigned>(fs/30.));publishDisplay();return true;
    }
    Submit submit(const FixedEQConfiguration& c) noexcept {
        unsigned d=0;if(!width||!LiveFixedLatencyEQBridge::requiredLatency(c,d))return Submit::invalid;
        if(d>budget)return Submit::needsPrepare;
        const auto route=banks[latest]->incremental(c);
        if(route!=Submit::structural)return route;
        unsigned id=none;for(unsigned i=0;i<bankCount;++i){bool expected=true;if(free[i].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){id=i;break;}}
        if(id==none)return Submit::busy;
        auto p=make(rate,width,budget,c);if(!p){release(id);return Submit::invalid;}
        p->revision=++nextRevision;banks[id]=std::move(p);latest=id;
        requested.store(banks[id]->status(),std::memory_order_release);
        const auto old=pending.exchange(id,std::memory_order_acq_rel);if(old!=none)release(old);
        return Submit::structural;
    }
    // Only the latest bank is eligible, as for the other incremental paths.
    bool submitSpectralTiming(const SpectralBandConfiguration& cfg,bool allowEnvelope=false) noexcept {
        return width&&banks[latest]&&banks[latest]->fixed&&banks[latest]->fixed->submitSpectralTiming(cfg,allowEnvelope);
    }
    bool submitFixedDynamicControls(const AdaptiveHybridConfiguration& cfg) noexcept {
        return width&&banks[latest]&&banks[latest]->fixed&&banks[latest]->fixed->submitDynamicControls(cfg);
    }
    bool submitFixedStaticGainControls(const AdaptiveHybridConfiguration& cfg) noexcept {
        return width&&banks[latest]&&banks[latest]->fixed&&banks[latest]->fixed->submitStaticGainControls(cfg);
    }
    unsigned latencySamples() const noexcept{return budget;}
    unsigned warmFrames() const noexcept{return warm;}
    unsigned fadeIntervals() const noexcept{return fade;}
    // Structural bank status ONLY. Does not report incremental target settling.
    BankStatus activeBank() const noexcept{return decode(active.load(std::memory_order_acquire));}
    BankStatus requestedBank() const noexcept{return decode(requested.load(std::memory_order_acquire));}
    bool tryReadDisplay(EQDisplaySnapshot& out) noexcept{return display.tryRead(out);}
    void selectSpectralDetail(unsigned slot) noexcept {detailSlot.store(slot<slotCount?slot:slotCount,std::memory_order_relaxed);}
    void reset() noexcept {if(width){banks[current]->reset();if(target!=none)banks[target]->reset();age=0;publishDisplay();}}
    template<class Reader> bool processFloat(float* const* p,int ch,int n,Reader&& read) noexcept {
        if(!width||ch!=static_cast<int>(width)||n<0)return false;
        if(!n)return true;
        if(!p||!p[0]||(width==2&&(!p[1]||p[0]==p[1])))return false;
        for(int off=0;off<n;){unsigned k=std::min(blockCap,static_cast<unsigned>(n-off));
            if(target==none){target=pending.exchange(none,std::memory_order_acq_rel);age=0;}
            else if(age<=warm&&pending.load(std::memory_order_acquire)!=none){
                // The target has not contributed to output yet. Skip obsolete
                // warm-up, but never interrupt a fade once it has become audible.
                const auto next=pending.exchange(none,std::memory_order_acq_rel);
                if(next!=none){const auto obsolete=target;target=next;age=0;release(obsolete);}
            }
            auto& currentBank=*banks[current];
            if(currentBank.fixed){const auto slot=detailSlot.load(std::memory_order_relaxed);currentBank.fixed->selectSpectralDisplayLane(slot<slotCount?currentBank.nodeLane[slot]:slotCount);}
            float* main[]{p[0]+off,width==2?p[1]+off:nullptr};
            auto key=[&](int i,unsigned extra) noexcept{return read(off+i,extra);};
            if(target==none){banks[current]->process(main,static_cast<int>(k),key);advanceDisplay(k);off+=static_cast<int>(k);continue;}
            k=std::min(k,warm+fade+1-age);
            float* other[]{scratch[0].data(),width==2?scratch[1].data():nullptr};
            for(unsigned c=0;c<width;++c)std::copy_n(main[c],k,other[c]);
            banks[current]->process(main,static_cast<int>(k),key);banks[target]->process(other,static_cast<int>(k),key);
            for(unsigned i=0;i<k;++i,++age){if(age<=warm)continue;const auto f=age-warm;
                if(f==fade){for(unsigned c=0;c<width;++c)main[c][i]=other[c][i];continue;}
                const double t=double(f)/fade,w=t*t*(3.-2.*t);
                for(unsigned c=0;c<width;++c)main[c][i]=static_cast<float>((1.-w)*main[c][i]+w*other[c][i]);
            }
            if(age==warm+fade+1){const auto previous=current;current=target;target=none;age=0;active.store(banks[current]->status(),std::memory_order_release);release(previous);}
            advanceDisplay(k);off+=static_cast<int>(k);
        }return true;
    }
    bool process(float* const* p,int ch,int n) noexcept{return processFloat(p,ch,n,[](int,unsigned) noexcept{return KeyPair{};});}
};
}
