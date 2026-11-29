#include "IntegratedLoudnessGate.h"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "LoudnessHistogram.h"

namespace synthcat::dsp
{
    namespace
    {
        constexpr double kBinWidth = 0.05;
        constexpr double kMinLufs = LoudnessHistogram::kLowestLufs;
        // The meter accepts amplitudes |x| <= 1e18. Even after K-weighting and stereo summation,
        // +400 LUFS leaves headroom over that input limit.
        constexpr int kSpillBins = 9400;    // -70 to +400 LUFS

        double pooledKey (double energy) noexcept
        {
            const double lufs = LoudnessHistogram::kLufsOffset + 10.0 * std::log10 (energy);
            const auto bin = std::clamp ((int) std::floor ((lufs - kMinLufs) / kBinWidth), 0, kSpillBins - 1);
            const double centre = kMinLufs + (bin + 0.5) * kBinWidth;
            return std::pow (10.0, (centre - LoudnessHistogram::kLufsOffset) / 10.0);
        }
    }

    void IntegratedLoudnessGate::prepare (uint32_t exactCapacity)
    {
        exactLimit = std::clamp (exactCapacity, 1u, kExactCapacity);
        nodes.resize (exactLimit + kSpillBins + 1u);
        reset();
    }

    void IntegratedLoudnessGate::reset() noexcept
    {
        // Old nodes are overwritten on reuse. The empty subtree at index 0 is never modified.
        root = used = 0;
        pooled = false;
    }

    void IntegratedLoudnessGate::add (double energy) noexcept
    {
        assert (! nodes.empty() && std::isfinite (energy) && energy > 0.0);
        double key = energy;
        if (used >= exactLimit)
        {
            // An existing key can be updated indefinitely without consuming another node.
            auto i = root;
            while (i != 0)
            {
                const auto& node = nodes[i];
                if (energy < node.key)       i = node.left;
                else if (energy > node.key)  i = node.right;
                else                         break;
            }

            if (i == 0)
            {
                key = pooledKey (energy);
                pooled = true;
            }
        }

        root = insert (root, key, energy);
    }

    IntegratedLoudnessGate::Index IntegratedLoudnessGate::insert (Index current, double key, double energy) noexcept
    {
        if (current == 0)
        {
            // At most exactLimit exact keys plus one key per spill bin can be inserted.
            assert (static_cast<std::size_t> (used) + 1 < nodes.size());
            nodes[++used] = { key, energy, energy, 1, 1, 0, 0, 1 };
            return used;
        }

        auto& node = nodes[current];
        if (key < node.key)       node.left = insert (node.left, key, energy);
        else if (key > node.key)  node.right = insert (node.right, key, energy);
        else
        {
            node.sum += energy;
            ++node.count;
        }
        update (current);

        const auto balance = nodes[node.left].height - nodes[node.right].height;
        if (balance > 1)
        {
            if (key > nodes[node.left].key)
                node.left = rotateLeft (node.left);
            return rotateRight (current);
        }
        if (balance < -1)
        {
            if (key < nodes[node.right].key)
                node.right = rotateRight (node.right);
            return rotateLeft (current);
        }
        return current;
    }

    void IntegratedLoudnessGate::update (Index current) noexcept
    {
        auto& node = nodes[current];
        const auto& left = nodes[node.left];
        const auto& right = nodes[node.right];
        node.subtreeSum = node.sum + left.subtreeSum + right.subtreeSum;
        node.subtreeCount = node.count + left.subtreeCount + right.subtreeCount;
        node.height = 1 + std::max (left.height, right.height);
    }

    IntegratedLoudnessGate::Index IntegratedLoudnessGate::rotateLeft (Index current) noexcept
    {
        const auto pivot = nodes[current].right;
        nodes[current].right = nodes[pivot].left;
        nodes[pivot].left = current;
        update (current);
        update (pivot);
        return pivot;
    }

    IntegratedLoudnessGate::Index IntegratedLoudnessGate::rotateRight (Index current) noexcept
    {
        const auto pivot = nodes[current].left;
        nodes[current].left = nodes[pivot].right;
        nodes[pivot].right = current;
        update (current);
        update (pivot);
        return pivot;
    }

    IntegratedLoudnessGate::Result IntegratedLoudnessGate::measure() const noexcept
    {
        if (root == 0)
            return {};

        // -10 LU in linear power; no log/pow or quantisation at the exact gate.
        const auto& all = nodes[root];
        const double threshold = (all.subtreeSum / (double) all.subtreeCount) * 0.1;

        Result result { 0.0, 0, ! pooled };
        double sum = 0.0;
        auto current = root;
        while (current != 0)
        {
            const auto& node = nodes[current];
            if (node.key > threshold)
            {
                const auto& above = nodes[node.right];
                sum += node.sum + above.subtreeSum;
                result.blocks += node.count + above.subtreeCount;
                current = node.left;
            }
            else
                current = node.right;
        }
        if (result.blocks != 0)
            result.meanSquare = sum / (double) result.blocks;
        return result;
    }
}
