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
    const unsigned hop,fft;
    const SpectralBandConfiguration initial;
    const std::array<unsigned,24> leaders;
    struct Slot {
        SpectralTimingFrame timing;
        std::array<std::vector<double>,24> masks;
        std::array<SpectralBandEnvelope,24> cached{};
    };
    std::array<Slot,3> slots{};
    std::atomic<unsigned> middle{1};
    unsigned writer=2,reader=0;
    std::uint64_t nextRevision=0;
    std::atomic<std::uint64_t> adopted{0};
    static bool sameDetector(const SpectralBandSettings& a,const SpectralBandSettings& b) noexcept {
        const auto& x=a.dynamics;const auto& y=b.dynamics;
        return a.enabled==b.enabled&&a.source==b.source&&a.envelope.shape==b.envelope.shape&&x.lowHz==y.lowHz&&x.highHz==y.highHz&&
            x.prominenceDb==y.prominenceDb&&x.ratio==y.ratio&&x.gateDb==y.gateDb&&x.link==y.link&&
            x.radius==y.radius&&x.guard==y.guard&&x.smooth==y.smooth;
    }
    // Geometry is immutable. Different depth caps require separate smoothed
    // goals, but independently allocated lanes can regroup without resetting.
    static bool sameGroup(const SpectralBandSettings& a,const SpectralBandSettings& b) noexcept {
        const auto& x=a.dynamics;const auto& y=b.dynamics;
        return a.source==b.source&&x.prominenceDb==y.prominenceDb&&x.ratio==y.ratio&&x.maxCutDb==y.maxCutDb&&x.gateDb==y.gateDb&&
            x.link==y.link&&x.radius==y.radius&&x.guard==y.guard&&x.smooth==y.smooth;
    }
    static bool activeParametric(const SpectralBandSettings& b) noexcept {
        return b.enabled&&b.envelope.shape!=SpectralEnvelopeShape::region&&b.dynamics.ratio!=1.&&b.dynamics.maxCutDb>0.;
    }
public:
    SpectralTimingMailbox(double fs,unsigned h,const SpectralBandConfiguration& cfg,const std::array<unsigned,24>& ids,unsigned fftSize=0):rate(fs),hop(h),fft(fftSize),initial(cfg),leaders(ids){
        if(fft)for(auto& slot:slots)for(unsigned i=0;i<24;++i){const auto& b=cfg[i];
            slot.cached[i]=b.envelope;
            if(b.enabled&&b.envelope.shape!=SpectralEnvelopeShape::region&&b.dynamics.ratio!=1.&&b.dynamics.maxCutDb!=0.&&leaders[i]==24){
                auto& mask=slot.masks[i];mask.resize(fft/2+1);
                for(unsigned k=0;k<mask.size();++k)mask[k]=b.envelope.weight(double(k)*rate/fft);
            }
        }
    }
    bool submit(const SpectralBandConfiguration& cfg,bool allowEnvelope=false) noexcept {
        SpectralTimingFrame f;f.regroup=fft!=0;f.detectorLeader.fill(24);
        for(unsigned i=0;i<24;++i){const auto& a=initial[i];const auto& b=cfg[i];const auto& d=b.dynamics;
            if(!sameDetector(a,b)||!b.envelope.valid()||!std::isfinite(d.attackMs)||d.attackMs<.01||d.attackMs>1000.||!std::isfinite(d.releaseMs)||d.releaseMs<1.||d.releaseMs>5000.)return false;
            if((!b.enabled||b.envelope.shape==SpectralEnvelopeShape::region)&&(d.attackMs!=a.dynamics.attackMs||d.releaseMs!=a.dynamics.releaseMs))return false;
            if(!(a.envelope==b.envelope)&&(!allowEnvelope||!fft||!b.enabled||b.envelope.shape==SpectralEnvelopeShape::region))return false;
            if(!std::isfinite(d.maxCutDb)||d.maxCutDb<0.||d.maxCutDb>30.||
                (d.maxCutDb!=a.dynamics.maxCutDb&&(!allowEnvelope||!fft||!activeParametric(a)||!activeParametric(b))))return false;
            f.depth[i]=d.maxCutDb;
            f.attack[i]=-std::expm1(-1000.*hop/(rate*d.attackMs));f.release[i]=-std::expm1(-1000.*hop/(rate*d.releaseMs));
        }
        // A prepared full-state alias cannot split without separate histories.
        for(unsigned i=0;i<24;++i)if(leaders[i]<24&&(cfg[i].dynamics.attackMs!=cfg[leaders[i]].dynamics.attackMs||cfg[i].dynamics.releaseMs!=cfg[leaders[i]].dynamics.releaseMs||!(cfg[i].envelope==cfg[leaders[i]].envelope)||f.depth[i]!=f.depth[leaders[i]]))return false;
        if(f.regroup)for(unsigned i=0;i<24;++i){
            if(leaders[i]<24||!activeParametric(cfg[i]))continue;
            for(unsigned j=0;j<i;++j)if(leaders[j]==24&&f.detectorLeader[j]==24&&activeParametric(cfg[j])&&sameGroup(cfg[i],cfg[j])){f.detectorLeader[i]=j;break;}
        }
        auto& slot=slots[writer];
        for(unsigned i=0;i<24;++i)if(!slot.masks[i].empty()&&!(slot.cached[i]==cfg[i].envelope)){
            auto& m=slot.masks[i];for(unsigned k=0;k<m.size();++k)m[k]=cfg[i].envelope.weight(double(k)*rate/fft);
            slot.cached[i]=cfg[i].envelope;
        }
        f.revision=++nextRevision;slot.timing=f;writer=middle.exchange(writer|dirty,std::memory_order_acq_rel)&mask;return true;
    }
    void consume(OptimizedSpectralMultiDynamics& engine) noexcept {
        if(!engine.canAdoptTiming()||!(middle.load(std::memory_order_acquire)&dirty))return;
        engine.detachLiveEnvelopes(); // no reads from the old slot after exchange
        reader=middle.exchange(reader,std::memory_order_acq_rel)&mask;
        const auto& slot=slots[reader];if(engine.adoptTiming(slot.timing,fft?&slot.masks:nullptr))adopted.store(slot.timing.revision,std::memory_order_release);
    }
    std::uint64_t revision() const noexcept {return adopted.load(std::memory_order_acquire);}
};
}
