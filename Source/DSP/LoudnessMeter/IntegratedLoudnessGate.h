#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace synthcat::dsp
{
    /** BS.1770 relative gate for blocks already above the absolute threshold.

        The preallocated AVL tree stores exact keys (linear block energies), including multiplicities,
        and the count and energy sum of each subtree. Insertion and gate queries are logarithmic.
        After exhausting the distinct-key budget, only new keys are pooled at 0.05 LU bin centres.
        Keys already present keep their resolution. Counts and sums always include the entire session. */
    class IntegratedLoudnessGate
    {
    public:
        static constexpr uint32_t kExactCapacity = 65536;

        struct Result
        {
            double meanSquare = 0.0;
            uint64_t blocks = 0;
            bool exact = true;
        };

        void prepare (uint32_t exactCapacity = kExactCapacity);
        void reset() noexcept;
        void add (double meanSquare) noexcept;
        Result measure() const noexcept;
        std::size_t getStorageBytes() const noexcept { return nodes.size() * sizeof (Node); }

    private:
        using Index = uint32_t;
        struct Node
        {
            double key = 0.0, sum = 0.0, subtreeSum = 0.0;
            uint64_t count = 0, subtreeCount = 0;
            Index left = 0, right = 0;
            int height = 0;
        };

        Index insert (Index current, double key, double energy) noexcept;
        Index rotateLeft (Index current) noexcept;
        Index rotateRight (Index current) noexcept;
        void update (Index current) noexcept;

        std::vector<Node> nodes;      // index 0 is the empty subtree
        Index root = 0, used = 0, exactLimit = 0;
        bool pooled = false;
    };
}
