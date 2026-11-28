#pragma once

#include <algorithm>
#include <array>
#include <atomic>

namespace synthcat::dsp
{
    /** Loudness history for the graph: one point per 100 ms for the last 10 minutes.
        Written by the audio thread, read by the GUI. Each value is an individually atomic float, so a
        reader can never observe a torn value; the oldest entries (which the writer may be about to
        overwrite) are never handed out. Values below the floor are stored as the floor. */
    class LoudnessHistory
    {
    public:
        static constexpr int    kCapacity = 6000;
        static constexpr double kPointsPerSecond = 10.0;
        static constexpr float  kFloorDb = -120.0f;

        struct Point { float momentary, shortTerm, truePeak; };

        LoudnessHistory() { clear(); for (int i = 0; i < kCapacity; ++i) { m[(size_t) i] = s[(size_t) i] = t[(size_t) i] = kFloorDb; } }

        void clear() noexcept { written.store (0, std::memory_order_release); }

        void push (float momentaryLufs, float shortTermLufs, float truePeakDb) noexcept
        {
            const auto n = written.load (std::memory_order_relaxed);
            const auto i = (size_t) (n % (uint64_t) kCapacity);
            m[i].store (std::max (momentaryLufs, kFloorDb), std::memory_order_relaxed);
            s[i].store (std::max (shortTermLufs, kFloorDb), std::memory_order_relaxed);
            t[i].store (std::max (truePeakDb, kFloorDb), std::memory_order_relaxed);
            written.store (n + 1, std::memory_order_release);
        }

        /** Copies up to maxPoints of the newest points, oldest first. Returns how many were copied. */
        int copyLatest (Point* dest, int maxPoints) const noexcept
        {
            constexpr uint64_t kSafetyMargin = 64;
            const uint64_t n = written.load (std::memory_order_acquire);
            const uint64_t usable = n > (uint64_t) kCapacity ? (uint64_t) kCapacity - kSafetyMargin : n;
            const int count = (int) std::min<uint64_t> (usable, (uint64_t) std::max (0, maxPoints));
            const uint64_t first = n - (uint64_t) count;
            for (int k = 0; k < count; ++k)
            {
                const auto i = (size_t) ((first + (uint64_t) k) % (uint64_t) kCapacity);
                dest[k] = { m[i].load (std::memory_order_relaxed), s[i].load (std::memory_order_relaxed), t[i].load (std::memory_order_relaxed) };
            }
            return count;
        }

        uint64_t getNumWritten() const noexcept { return written.load (std::memory_order_acquire); }

    private:
        std::array<std::atomic<float>, kCapacity> m, s, t;
        std::atomic<uint64_t> written { 0 };
    };
}
