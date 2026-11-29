#pragma once

#include <atomic>
#include <cstdint>
#include <type_traits>

namespace synthcat::dsp
{
    /** Wait-free single-producer / single-consumer "latest value" mailbox (triple buffer).
        The audio thread writes with beginWrite()/publish(); the GUI thread reads with read().
        The reader always gets a complete, untorn copy of the most recently published value. */
    template <typename T>
    class TripleBuffer
    {
        static_assert (std::is_trivially_copyable_v<T>, "TripleBuffer holds plain data only");

    public:
        /** Writer: slot to fill. Valid until publish(). */
        T& beginWrite() noexcept { return slots[back]; }

        void publish() noexcept
        {
            back = middle.exchange ((uint8_t) (back | kDirty), std::memory_order_acq_rel) & kMask;
        }

        /** Reader: copies the newest published value into `out`. Returns true if it was new since the last call. */
        bool read (T& out) noexcept
        {
            return readWith (out, [](T& dst, const T& src) noexcept { dst = src; });
        }

        // The copier runs on the sole reader while it owns the front slot.
        // It must not retain references into that slot. No new synchronization semantics.
        template <class Copier>
        bool readWith (T& out, Copier copy) noexcept
        {
            bool fresh = false;
            if (middle.load (std::memory_order_acquire) & kDirty)
            {
                front = middle.exchange ((uint8_t) front, std::memory_order_acq_rel) & kMask;
                fresh = true;
            }
            copy (out, slots[front]);
            return fresh;
        }

    private:
        static constexpr uint8_t kDirty = 0x80, kMask = 0x03;
        T slots[3] {};
        int back = 0, front = 2;
        std::atomic<uint8_t> middle { 1 };
        static_assert (std::atomic<uint8_t>::is_always_lock_free, "TripleBuffer must be lock-free");
    };
}
