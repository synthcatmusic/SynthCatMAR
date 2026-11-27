#pragma once

namespace synthcat::test
{
    /** How much of the program's heap traffic the tracker can see on this build.
          Full            every malloc/new on the tracked thread (Linux/glibc link-time wrap;
                          MSVC Debug CRT allocation hook)
          OperatorNewOnly global operator new/new[] only (MSVC Release, macOS): std::vector, std::string,
                          `new` are caught; direct malloc/calloc/realloc (e.g. juce::HeapBlock, AudioBuffer) are NOT
          None            nothing is tracked; tests that need it report an explicit SKIP */
    enum class AllocCoverage { None, OperatorNewOnly, Full };

    AllocCoverage allocationCoverage() noexcept;
    const char*   allocationCoverageDescription() noexcept;
    inline bool   trackingAvailable() noexcept { return allocationCoverage() != AllocCoverage::None; }

    void beginTracking() noexcept;
    long endTracking() noexcept;      // number of allocations on this thread since beginTracking()

    struct ScopedAllocationCounter
    {
        ScopedAllocationCounter() noexcept { beginTracking(); }
        long finish() noexcept { return endTracking(); }
    };
}
