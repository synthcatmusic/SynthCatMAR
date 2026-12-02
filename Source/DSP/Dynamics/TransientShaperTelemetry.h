#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace synthcat::dynamics {
// Single audio writer, multiple readers; latest nonempty segment, internal wet gain.
class TransientShaperTelemetry {
public:
    struct Snapshot { std::uint32_t sequence=0; float minimumDb=0.f,maximumDb=0.f; };
    void invalidate() noexcept { packed.store(0,std::memory_order_release); }
    void publish(double minimumDb,double maximumDb) noexcept {
        if(!std::isfinite(minimumDb)||!std::isfinite(maximumDb)||minimumDb>maximumDb){invalidate();return;}
        if(++sequence==0)++sequence;
        packed.store((std::uint64_t(sequence)<<32)|(std::uint64_t(encode(minimumDb))<<16)|encode(maximumDb),std::memory_order_release);
    }
    bool read(Snapshot& out) const noexcept {
        const auto v=packed.load(std::memory_order_acquire);
        if(v==0){out={};return false;}
        out={static_cast<std::uint32_t>(v>>32),decode((v>>16)&0xffffu),decode(v&0xffffu)};
        return true;
    }
private:
    static std::uint16_t encode(double db) noexcept {return static_cast<std::uint16_t>(std::lround((std::clamp(db,-24.,24.)+24.)*100.));}
    static float decode(std::uint64_t value) noexcept {return static_cast<float>(static_cast<int>(value)-2400)/100.f;}
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free,"Transient gain mailbox must be lock-free");
    std::atomic<std::uint64_t> packed{0};
    std::uint32_t sequence=0;
};
} // namespace synthcat::dynamics
