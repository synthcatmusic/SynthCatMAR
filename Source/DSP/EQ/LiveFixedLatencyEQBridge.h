#pragma once
#include "FixedLatencyEQBridge.h"
#include <atomic>
#include <cstdint>

namespace synthcat::eq {
// 8.9d.1: experimental SPSC control/audio bridge. One immutable latency
// budget per preparation. Configuration design/destruction on control owner;
// process/reset on audio owner. Both stopped for prepare/destruction.
class LiveFixedLatencyEQBridge {
    struct Bank {
        FixedLatencyEQBridge engine;
        std::array<std::vector<float>,2> padding;
        unsigned delay=0, cursor=0, width=0;
        bool prepare(double rate,unsigned ch,unsigned budget,const FixedEQConfiguration& cfg) {
            if(!engine.prepare(rate,ch,cfg)||engine.latencySamples()>budget)return false;
            width=ch;delay=budget-engine.latencySamples();
            for(unsigned c=0;c<ch;++c)padding[c].assign(delay,0.f);
            return true;
        }
        void reset() noexcept {engine.reset();cursor=0;for(auto& p:padding)std::fill(p.begin(),p.end(),0.f);}
        template<class Reader> void process(float* const* p,int n,Reader&& read) noexcept {
            engine.processFloat(p,static_cast<int>(width),n,read);
            if(delay)for(int i=0;i<n;++i){for(unsigned c=0;c<width;++c)std::swap(p[c][i],padding[c][cursor]);if(++cursor==delay)cursor=0;}
        }
    };
public:
    enum class Submit { accepted, busy, invalid, needsPrepare };
    static constexpr unsigned maxBudget=8192+512+8192+4096, blockCap=256, bankCount=4;
    static_assert(std::atomic<unsigned>::is_always_lock_free&&std::atomic<bool>::is_always_lock_free&&std::atomic<std::uint64_t>::is_always_lock_free);
    // Cheap topology check; full engine validation still required on submit.
    static bool requiredLatency(const FixedEQConfiguration& cfg,unsigned& out) noexcept {
        unsigned d=0;
        switch(cfg.mode){case HostEQMode::minimum:case HostEQMode::analogExperimental:break;
        case HostEQMode::linear:
            if(!linearDelay(cfg.resolution)||(cfg.partition!=128&&cfg.partition!=256&&cfg.partition!=512))return false;
            d=linearDelay(cfg.resolution)+cfg.partition;break;
        default:return false;}
        if(cfg.spectralEnabled){if((cfg.fft!=1024&&cfg.fft!=2048&&cfg.fft!=4096&&cfg.fft!=8192)||(cfg.overlap!=2&&cfg.overlap!=4&&cfg.overlap!=8))return false;d+=cfg.fft+cfg.fft/cfg.overlap;}
        out=d;return true;
    }
    bool prepare(double fs,unsigned ch,unsigned budget,const FixedEQConfiguration& cfg) noexcept {
        unsigned d=0;if(!std::isfinite(fs)||fs<8000||fs>384000||(ch!=1&&ch!=2)||budget>maxBudget||!requiredLatency(cfg,d)||d>budget)return false;
        auto p=make(fs,ch,budget,cfg);if(!p)return false;
        for(auto& b:banks)b.reset();
        banks[0]=std::move(p);
        rate=fs;width=ch;latency=budget;current=0;target=none;age=0;nextRevision=1;
        // At least the finite FIR/WOLA support plus 50 ms. Adaptive detector
        // histories and high-Q IIR tails are not guaranteed fully settled.
        warm=2*budget+static_cast<unsigned>(std::llround(fs*.050));
        fade=std::max(1u,static_cast<unsigned>(std::llround(fs*.020)));
        revisions[0]=1;applied.store(1,std::memory_order_relaxed);pending.store(none,std::memory_order_relaxed);
        for(unsigned i=0;i<bankCount;++i)free[i].store(i!=0,std::memory_order_relaxed);
        return true;
    }
    Submit submit(const FixedEQConfiguration& cfg) noexcept {
        unsigned d=0;if(!width||!requiredLatency(cfg,d))return Submit::invalid;
        if(d>latency)return Submit::needsPrepare;
        unsigned id=none;
        for(unsigned i=0;i<bankCount;++i){bool expected=true;if(free[i].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){id=i;break;}}
        if(id==none)return Submit::busy;
        auto p=make(rate,width,latency,cfg);if(!p){release(id);return Submit::invalid;}
        banks[id]=std::move(p);revisions[id]=++nextRevision;
        const auto old=pending.exchange(id,std::memory_order_acq_rel);if(old!=none)release(old);
        return Submit::accepted;
    }
    unsigned latencySamples() const noexcept{return latency;}
    unsigned warmFrames() const noexcept{return warm;}
    unsigned fadeIntervals() const noexcept{return fade;}
    std::uint64_t appliedRevision() const noexcept{return applied.load(std::memory_order_acquire);}
    // Audio owner only. Restart both owned banks, leave pending publication intact.
    void reset() noexcept {if(width){banks[current]->reset();if(target!=none)banks[target]->reset();age=0;}}
    template<class Reader> bool processFloat(float* const* ch,int count,int n,Reader&& read) noexcept {
        if(!width||count!=static_cast<int>(width)||n<0)return false;
        if(n==0)return true;
        if(!ch||!ch[0]||(width==2&&(!ch[1]||ch[0]==ch[1])))return false;
        for(int off=0;off<n;){
            unsigned k=std::min(blockCap,static_cast<unsigned>(n-off));
            if(target==none){target=pending.exchange(none,std::memory_order_acq_rel);age=0;}
            float* main[]{ch[0]+off,width==2?ch[1]+off:nullptr};
            auto key=[&](int i,unsigned extra) noexcept{return read(off+i,extra);};
            if(target==none){banks[current]->process(main,static_cast<int>(k),key);off+=static_cast<int>(k);continue;}
            k=std::min(k,warm+fade+1-age);
            float* other[]{scratch[0].data(),width==2?scratch[1].data():nullptr};
            for(unsigned c=0;c<width;++c)std::copy_n(main[c],k,other[c]);
            banks[current]->process(main,static_cast<int>(k),key);
            banks[target]->process(other,static_cast<int>(k),key);
            for(unsigned i=0;i<k;++i,++age){if(age<=warm)continue;const auto f=age-warm;
                if(f==fade){for(unsigned c=0;c<width;++c)main[c][i]=other[c][i];continue;}
                const double t=double(f)/fade,w=t*t*(3.-2.*t);
                for(unsigned c=0;c<width;++c)main[c][i]=static_cast<float>((1.-w)*main[c][i]+w*other[c][i]);
            }
            if(age==warm+fade+1){const auto previous=current;current=target;target=none;age=0;applied.store(revisions[current],std::memory_order_release);release(previous);}
            off+=static_cast<int>(k);
        }return true;
    }
    bool process(float* const* p,int ch,int n) noexcept{return processFloat(p,ch,n,[](int,unsigned) noexcept{return KeyPair{};});}
    bool processHistory(float* const* p,int ch,int n,const dsp::SidechainHistory& h,int prefix,int offset=0) noexcept {
        using H=dsp::SidechainHistory;
        if(prefix<0||prefix>H::maxDelay||latency>static_cast<unsigned>(H::maxDelay-prefix)||offset<0||offset>H::maxChunk||n<0||n>H::maxChunk-offset)return false;
        return processFloat(p,ch,n,[&](int i,unsigned extra) noexcept {const int d=prefix+static_cast<int>(extra);const auto a=h.read(H::Source::pre,d,offset+i),b=h.read(H::Source::external,d,offset+i);return KeyPair{{a.left,a.right,a.channels},{b.left,b.right,b.channels}};});
    }
private:
    static std::unique_ptr<Bank> make(double fs,unsigned ch,unsigned budget,const FixedEQConfiguration& cfg) noexcept {try{auto b=std::make_unique<Bank>();if(!b->prepare(fs,ch,budget,cfg))return {};return b;}catch(...){return {};}}
    static constexpr unsigned none=bankCount;
    void release(unsigned i) noexcept{free[i].store(true,std::memory_order_release);}
    std::array<std::unique_ptr<Bank>,bankCount> banks{};
    std::array<std::atomic<bool>,bankCount> free{};
    std::array<std::uint64_t,bankCount> revisions{};
    std::atomic<unsigned> pending{none};std::atomic<std::uint64_t> applied{0};
    std::uint64_t nextRevision=0;
    unsigned width=0,latency=0,current=0,target=none,age=0,warm=0,fade=1;double rate=0.;
    std::array<std::array<float,blockCap>,2> scratch{};
};
}
