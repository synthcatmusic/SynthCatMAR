#pragma once
#include "SpectralMultiDynamics.h"
#include <atomic>
#include <memory>
namespace synthcat::eq {
// Single control producer / single audio owner, stopped prepare/destruction.
// Fixed triple buffer; the producer can overwrite an unconsumed request but
// never the slot owned by the consumer. Full snapshots, latest wins.
class SpectralTimingMailbox {
    static_assert(std::atomic<unsigned>::is_always_lock_free&&std::atomic<std::uint64_t>::is_always_lock_free);
    static constexpr unsigned dirty=4,mask=3;
    const double rate;
    const unsigned hop;
    const SpectralBandConfiguration initial;
    const std::array<unsigned,24> leaders;
    std::array<SpectralTimingFrame,3> slots{};
    std::atomic<unsigned> middle{1};
    unsigned writer=2,reader=0;
    std::uint64_t nextRevision=0;
    std::atomic<std::uint64_t> adopted{0};
    static bool sameDetector(const SpectralBandSettings& a,const SpectralBandSettings& b) noexcept {
        const auto& x=a.dynamics;const auto& y=b.dynamics;
        return a.enabled==b.enabled&&a.source==b.source&&a.envelope==b.envelope&&x.lowHz==y.lowHz&&x.highHz==y.highHz&&
            x.prominenceDb==y.prominenceDb&&x.ratio==y.ratio&&x.maxCutDb==y.maxCutDb&&x.gateDb==y.gateDb&&x.link==y.link&&
            x.radius==y.radius&&x.guard==y.guard&&x.smooth==y.smooth;
    }
public:
    SpectralTimingMailbox(double fs,unsigned h,const SpectralBandConfiguration& cfg,const std::array<unsigned,24>& ids) noexcept:rate(fs),hop(h),initial(cfg),leaders(ids){}
    bool submit(const SpectralBandConfiguration& cfg) noexcept {
        SpectralTimingFrame f;
        for(unsigned i=0;i<24;++i){const auto& a=initial[i];const auto& b=cfg[i];const auto& d=b.dynamics;
            if(!sameDetector(a,b)||!std::isfinite(d.attackMs)||d.attackMs<.01||d.attackMs>1000.||!std::isfinite(d.releaseMs)||d.releaseMs<1.||d.releaseMs>5000.)return false;
            if((!b.enabled||b.envelope.shape==SpectralEnvelopeShape::region)&&(d.attackMs!=a.dynamics.attackMs||d.releaseMs!=a.dynamics.releaseMs))return false;
            f.attack[i]=-std::expm1(-1000.*hop/(rate*d.attackMs));f.release[i]=-std::expm1(-1000.*hop/(rate*d.releaseMs));
        }
        // A prepared full-state alias cannot split without separate histories.
        for(unsigned i=0;i<24;++i)if(leaders[i]<24&&(cfg[i].dynamics.attackMs!=cfg[leaders[i]].dynamics.attackMs||cfg[i].dynamics.releaseMs!=cfg[leaders[i]].dynamics.releaseMs))return false;
        f.revision=++nextRevision;slots[writer]=f;writer=middle.exchange(writer|dirty,std::memory_order_acq_rel)&mask;return true;
    }
    void consume(OptimizedSpectralMultiDynamics& engine) noexcept {
        if(!(middle.load(std::memory_order_acquire)&dirty))return;
        reader=middle.exchange(reader,std::memory_order_acq_rel)&mask;
        const auto& f=slots[reader];if(engine.adoptTiming(f))adopted.store(f.revision,std::memory_order_release);
    }
    std::uint64_t revision() const noexcept {return adopted.load(std::memory_order_acquire);}
};
}
