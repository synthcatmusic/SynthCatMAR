#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace synthcat::dsp
{
    /** One writer (audio or a serialised prepare), any number of readers with private buffers.

        An even revision brackets a complete history. Sequentially consistent atomics for both
        the revision and payload put their accesses in the same total order. If the same even
        revision is seen before and after the copy, no push or clear overlapped its payload loads.
        Every payload access is atomic even for a rejected copy. The writer never retries. */
    class LoudnessHistory
    {
    public:
        static constexpr int    kCapacity = 6000;
        static constexpr double kPointsPerSecond = 10.0;
        static constexpr float  kFloorDb = -120.0f;

        struct Point { float momentary, shortTerm, truePeak; };

        void clear() noexcept
        {
            const auto previous = revision.load (std::memory_order_relaxed);
            revision.store (previous + 1);
            written.store (0);
            revision.store (previous + 2);
        }

        void push (float momentaryLufs, float shortTermLufs, float truePeakDb) noexcept
        {
            const auto previous = revision.load (std::memory_order_relaxed);
            const auto n = written.load (std::memory_order_relaxed);
            auto& slot = slots[(std::size_t) (n % kCapacity)];
            revision.store (previous + 1);
            slot.momentary.store (std::max (momentaryLufs, kFloorDb));
            slot.shortTerm.store (std::max (shortTermLufs, kFloorDb));
            slot.truePeak.store (std::max (truePeakDb, kFloorDb));
            written.store (n + 1);
            revision.store (previous + 2);
        }

        /** Copies the newest points, oldest first. Returns -1 on contention; then discard dest.
            A successful 0 means the history is empty. Retries occur on the reader only. */
        int copyLatest (Point* dest, int maxPoints) const noexcept
        {
            for (int attempt = 0; attempt < 2; ++attempt)
            {
                const auto start = revision.load();
                if ((start & 1u) != 0)
                    continue;

                const auto n = written.load();
                // Preserve the number of points exposed by the previous graph after wrap.
                const auto visible = n > kCapacity ? (uint64_t) (kCapacity - 64) : n;
                const auto count = (int) std::min (visible, (uint64_t) std::max (0, maxPoints));
                const auto first = n - (uint64_t) count;
                for (int i = 0; i < count; ++i)
                {
                    const auto& slot = slots[(std::size_t) ((first + (uint64_t) i) % kCapacity)];
                    dest[i] = { slot.momentary.load(), slot.shortTerm.load(), slot.truePeak.load() };
                }

                if (revision.load() == start)
                    return count;
            }
            return -1;
        }

        uint64_t getNumWritten() const noexcept { return written.load(); }

    private:
        static_assert (std::atomic<uint64_t>::is_always_lock_free && std::atomic<float>::is_always_lock_free,
                       "The audio history requires lock-free atomics");

        struct Slot
        {
            std::atomic<float> momentary { kFloorDb }, shortTerm { kFloorDb }, truePeak { kFloorDb };
        };

        std::array<Slot, kCapacity> slots;
        std::atomic<uint64_t> written { 0 }, revision { 0 };
    };
}
