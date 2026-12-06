#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace synthcat::dsp
{
    struct AnalysisSample
    {
        std::uint64_t position = 0;
        float preL = 0, preR = 0, postL = 0, postR = 0;
        std::uint64_t instanceTag = 0;
    };

    // SPSC: begin/finish on the audio thread, pop on one analysis consumer.
    // prepare requires both threads stopped. All storage is allocated there.
    // Only complete paired input/output samples become visible to the consumer.
    class AnalysisCapture
    {
    public:
        bool prepare (std::uint32_t capacity = 65536)
        {
            if (capacity < 2 || capacity > 65536 || (capacity & (capacity-1)) != 0) return false;
            ring.resize (capacity);
            mask = capacity-1;
            written.store (0, std::memory_order_relaxed);
            consumed.store (0, std::memory_order_relaxed);
            lost.store (0, std::memory_order_relaxed);
            sourcePosition = 0; active = false; accepted = pending = start = 0;
            return true;
        }

        // The pointers cover count samples. A null right channel represents mono.
        // If full, drop the newest tail of the block; the next position exposes the gap.
        bool begin (const float* left, const float* right, std::uint32_t count, std::uint64_t instanceTag = 0) noexcept
        {
            if (ring.empty() || active || left == nullptr || count == 0) return false;
            start = written.load (std::memory_order_relaxed);
            const auto used = start - consumed.load (std::memory_order_acquire);
            accepted = std::min (count, static_cast<std::uint32_t> (ring.size()) - used);
            pending = count; mono = right == nullptr; active = true;
            for (std::uint32_t i = 0; i < accepted; ++i)
            {
                auto& s = ring[(start+i) & mask];
                s.position = sourcePosition+i;
                s.instanceTag = instanceTag;
                s.preL = left[i]; s.preR = mono ? left[i] : right[i];
            }
            sourcePosition += count;
            lost.fetch_add (count-accepted, std::memory_order_relaxed);
            return true;
        }

        bool finish (const float* left, const float* right, std::uint32_t count) noexcept
        {
            if (!active) return false;
            active = false;
            if (left == nullptr || count != pending || mono != (right == nullptr))
            {
                lost.fetch_add (accepted, std::memory_order_relaxed);
                return false;
            }
            for (std::uint32_t i = 0; i < accepted; ++i)
            {
                auto& s = ring[(start+i) & mask];
                s.postL = left[i]; s.postR = mono ? left[i] : right[i];
            }
            written.store (start+accepted, std::memory_order_release);
            return true;
        }

        std::size_t pop (AnalysisSample* destination, std::size_t maximum) noexcept
        {
            if (destination == nullptr || ring.empty()) return 0;
            const auto tail = consumed.load (std::memory_order_relaxed);
            const auto available = written.load (std::memory_order_acquire) - tail;
            const auto count = static_cast<std::uint32_t> (std::min (maximum, static_cast<std::size_t> (available)));
            for (std::uint32_t i = 0; i < count; ++i) destination[i] = ring[(tail+i) & mask];
            consumed.store (tail+count, std::memory_order_release);
            return count;
        }

        std::uint64_t droppedSamples() const noexcept { return lost.load (std::memory_order_relaxed); }

    private:
        static_assert (std::atomic<std::uint32_t>::is_always_lock_free, "32-bit indices must be lock-free");
        static_assert (std::atomic<std::uint64_t>::is_always_lock_free, "drop counter must be lock-free");
        std::vector<AnalysisSample> ring;
        std::uint32_t mask = 0, start = 0, pending = 0, accepted = 0;
        std::uint64_t sourcePosition = 0;
        bool active = false, mono = false;
        alignas (64) std::atomic<std::uint32_t> written { 0 };
        alignas (64) std::atomic<std::uint32_t> consumed { 0 };
        std::atomic<std::uint64_t> lost { 0 };
    };
}
