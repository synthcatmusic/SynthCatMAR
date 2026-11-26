#pragma once

#include <atomic>

namespace synthcat::test
{
    /** While a ScopedAllocationCounter is alive, heap allocations on the calling thread are counted.
        Only active on Linux builds (SYNTHCAT_TRACK_ALLOCATIONS); elsewhere count() is always 0. */
    bool trackingAvailable() noexcept;
    void beginTracking() noexcept;
    long endTracking() noexcept;      // returns number of allocations since beginTracking()

    struct ScopedAllocationCounter
    {
        ScopedAllocationCounter() noexcept { beginTracking(); }
        long finish() noexcept { return endTracking(); }
    };
}
