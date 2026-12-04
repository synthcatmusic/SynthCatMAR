#pragma once
#include "FixedLatencyEQBridge.h"
#include "SpectralTelemetryMailbox.h"
#include <atomic>
namespace synthcat::eq {
// Single audio producer, single UI consumer. Values belong to the current
// bank before output padding and chain bypass, not to the crossfaded output.
struct EQDisplaySnapshot {
    std::uint64_t sampleClock=0, bankRevision=0, targetRevision=0, incrementalRevision=0;
    unsigned kind=0, channels=0, latency=0;
    HostEQMode mode=HostEQMode::minimum;
    double sampleRate=0.;
    std::array<AdaptiveHybridReading,slotCount> dynamic{};
    SpectralTelemetrySnapshot spectral{}; // legacy-region telemetry, combined attenuation overlay
    std::array<float,slotCount> spectralNodePeak{};
    std::array<KeySource,slotCount> spectralNodeSource{};
    std::array<bool,slotCount> spectralNodeActive{};
    // Selected node, max attenuation across channels, same completed STFT frame
    // as spectral.attenuation. Valid only for slot<slotCount and bins>0.
    unsigned spectralDetailSlot=slotCount;
    std::array<float,SpectralTelemetrySnapshot::maxBins> spectralDetail{};
};
class EQDisplayMailbox {
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    static constexpr unsigned dirty=4,mask=3;
    std::array<EQDisplaySnapshot,3> slots{};
    std::atomic<unsigned> middle{1};
    unsigned writer=2,reader=0;
public:
    template<class Fill> void publish(Fill&& fill) noexcept {
        fill(slots[writer]);
        writer=middle.exchange(writer|dirty,std::memory_order_acq_rel)&mask;
    }
    bool tryRead(EQDisplaySnapshot& out) noexcept {
        if(!(middle.load(std::memory_order_acquire)&dirty))return false;
        reader=middle.exchange(reader,std::memory_order_acq_rel)&mask;
        out=slots[reader];return true;
    }
};
}
