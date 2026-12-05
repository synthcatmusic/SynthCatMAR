#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace synthcat::dynamics {
// Maximum per-channel detector level over one processing segment, independently
// for the peak and RMS lanes, before envelope/link/mode blending. Not programme
// output or the effective detector of a partially linked compressor.
struct CompressorDetectorLevels {
    double peakDb=-240.,rmsDb=-240.;
    void observe(bool rms,double db) noexcept {
        if(!std::isfinite(db))return;
        auto& v=rms?rmsDb:peakDb;
        v=std::max(v,std::clamp(db,-240.,120.));
    }
};
// Single audio writer, lock-free coherent pair, 0.01 dB quantisation.
class CompressorDetectorTelemetry {
public:
    struct Snapshot {std::uint32_t sequence=0;float peakDb=-240.f,rmsDb=-240.f;};
    void invalidate() noexcept {packed.store(0,std::memory_order_release);}
    void publish(CompressorDetectorLevels levels) noexcept {
        if(++sequence==0)++sequence;
        packed.store((std::uint64_t(sequence)<<32)|(std::uint64_t(encode(levels.peakDb))<<16)|encode(levels.rmsDb),std::memory_order_release);
    }
    bool read(Snapshot& out) const noexcept {
        const auto v=packed.load(std::memory_order_acquire);
        if(v==0){out={};return false;}
        out={std::uint32_t(v>>32),decode(std::uint16_t(v>>16)),decode(std::uint16_t(v))};
        return true;
    }
private:
    static std::uint16_t encode(double v) noexcept {
        return std::uint16_t(std::round((std::isfinite(v)?std::clamp(v,-240.,120.)+240.:0.)*100.));
    }
    static float decode(std::uint16_t v) noexcept {return float(v)/100.f-240.f;}
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free,"Detector mailbox must be lock-free");
    std::atomic<std::uint64_t> packed{0};
    std::uint32_t sequence=0;
};
}
