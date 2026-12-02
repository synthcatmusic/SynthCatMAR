#pragma once
#include "StereoCompressorCore.h"
#include <atomic>
#include <cstdint>

namespace synthcat::dynamics {
// Single audio writer, any number of readers. Coherent latest segment only;
// positive attenuation in dB, before makeup, dry/wet or chain bypass.
class CompressorTelemetry {
public:
    struct Snapshot { std::uint32_t sequence = 0; float leftDb = 0, rightDb = 0; };
    void invalidate() noexcept { packed.store(0,std::memory_order_release); }
    void publish(StereoGain minimum) noexcept {
        if (++sequence == 0) ++sequence;
        const auto l = encode(minimum.left), r = encode(minimum.right);
        packed.store((std::uint64_t(sequence)<<32) | (std::uint64_t(l)<<16) | r,std::memory_order_release);
    }
    bool read(Snapshot& out) const noexcept {
        const auto v = packed.load(std::memory_order_acquire);
        out = {static_cast<std::uint32_t>(v>>32), static_cast<float>((v>>16)&0xffffu)/100.f,
               static_cast<float>(v&0xffffu)/100.f};
        return out.sequence != 0;
    }
private:
    static std::uint16_t encode(double g) noexcept {
        if (!std::isfinite(g)) return 0;
        return static_cast<std::uint16_t>(std::round(-2000.0*std::log10(std::clamp(g,1.e-12,1.0))));
    }
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free,"GR mailbox must be lock-free");
    std::atomic<std::uint64_t> packed{0};
    std::uint32_t sequence=0;
};
} // namespace synthcat::dynamics
