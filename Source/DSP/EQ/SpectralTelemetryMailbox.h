#pragma once
#include "SpectralMultiDynamics.h"
#include <atomic>

namespace synthcat::eq {
// Single producer (audio owner), single consumer (UI). Triple-buffer latest
// snapshot: unread snapshots may be overwritten; neither owner waits. No
// pointers into audio state escape. Do not copy/move or destroy concurrently.
struct SpectralTelemetrySnapshot {
    static constexpr unsigned maxBins=4097;
    std::uint64_t frames=0;
    unsigned bins=0,channels=0;
    std::array<float,24> bandPeak{};
    std::array<KeySource,24> effective{};
    std::array<std::array<float,maxBins>,2> attenuation{};
};
class SpectralTelemetryMailbox {
    static_assert(std::atomic<unsigned>::is_always_lock_free,"SPSC telemetry requires lock-free unsigned atomics");
    static constexpr unsigned dirty=4,mask=3;
    std::array<SpectralTelemetrySnapshot,3> slots{};
    std::atomic<unsigned> middle{1};
    unsigned writer=2,reader=0; // accessed only by their respective owner
public:
    // Explicit, optional publication after a process call, not per sample.
    template<class Engine>
    void publish(const Engine& engine) noexcept {
        auto& dst=slots[writer];dst.frames=engine.frameCount();dst.channels=engine.channels();dst.bins=engine.fftSize()?engine.fftSize()/2+1:0;
        const auto& t=engine.telemetry();
        for(unsigned i=0;i<24;++i){dst.bandPeak[i]=static_cast<float>(t.peak(i));dst.effective[i]=t.effectiveSource(i);}
        for(unsigned c=0;c<dst.channels;++c)for(unsigned k=0;k<dst.bins;++k)dst.attenuation[c][k]=static_cast<float>(t.attenuation(c,k));
        writer=middle.exchange(writer|dirty,std::memory_order_acq_rel)&mask;
    }
    bool tryRead(SpectralTelemetrySnapshot& out) noexcept {
        if(!(middle.load(std::memory_order_acquire)&dirty))return false;
        reader=middle.exchange(reader,std::memory_order_acq_rel)&mask;
        out=slots[reader]; // only [0,channels) x [0,bins) defined
        return true;
    }
};
}
