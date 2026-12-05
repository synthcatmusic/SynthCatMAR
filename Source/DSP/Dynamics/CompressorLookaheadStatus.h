#pragma once
#include "CompressorLookahead.h"
#include <atomic>
#include <cstdint>

namespace synthcat::dynamics {
// Configuration and UI readout, not a live delay control. Only prepare publishes.
struct CompressorLookaheadStatus {
    int samples=-1;
    int tenths=0;
    bool available() const noexcept {return samples>=0;}
    double milliseconds() const noexcept {return tenths*.1;}
    static int requestedTenths(double ms) noexcept {
        return std::isfinite(ms)?static_cast<int>(std::llround(std::clamp(ms,0.,20.)*10.)):0;
    }
    bool pending(double requestedMs) const noexcept {
        return !available()||requestedTenths(requestedMs)!=tenths;
    }
};
class CompressorLookaheadPublication {
public:
    void invalidate() noexcept {packed.store(unavailable,std::memory_order_release);}
    void publish(int tenths,int samples) noexcept {
        if(tenths<0||tenths>200||samples<0||samples>CompressorLookahead::maxSamples){invalidate();return;}
        packed.store((std::uint32_t(tenths)<<16)|std::uint32_t(samples),std::memory_order_release);
    }
    CompressorLookaheadStatus read() const noexcept {
        const auto v=packed.load(std::memory_order_acquire);
        if(v==unavailable)return {};
        return {int(v&0xffffu),int(v>>16)};
    }
private:
    static constexpr std::uint32_t unavailable=0xffffffffu;
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
    std::atomic<std::uint32_t> packed{unavailable};
};
}
