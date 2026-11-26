#pragma once

#include <atomic>

namespace synthcat::dsp
{
    /** Audio-thread -> GUI-thread peak mailbox. Lock-free, wait-free for the reader,
        and never allocates. The audio thread calls update(); the GUI calls take(). */
    class AtomicPeak
    {
    public:
        void update (float candidate) noexcept
        {
            auto current = value.load (std::memory_order_relaxed);
            while (candidate > current
                   && ! value.compare_exchange_weak (current, candidate, std::memory_order_relaxed))
            {
            }
        }

        /** Returns the maximum seen since the previous call and resets to zero. */
        float take() noexcept { return value.exchange (0.0f, std::memory_order_relaxed); }

    private:
        std::atomic<float> value { 0.0f };
        static_assert (std::atomic<float>::is_always_lock_free, "AtomicPeak must be lock-free");
    };
}
