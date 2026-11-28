#include "LoudnessHistogram.h"

#include <algorithm>
#include <cmath>

namespace synthcat::dsp
{
    void LoudnessHistogram::add (double loudness, double z) noexcept
    {
        int bin = (int) std::floor ((loudness - kLowestLufs) / kBinWidth);
        bin = std::min (std::max (bin, 0), kNumBins - 1);
        ++counts[(size_t) bin];
        energies[(size_t) bin] += z;
        ++total;
    }

    LoudnessHistogram::GatedMean LoudnessHistogram::gatedMean (double relativeGateLu) const noexcept
    {
        GatedMean r;
        if (total == 0)
            return r;

        double energy = 0.0;
        for (int b = 0; b < kNumBins; ++b)
            energy += energies[(size_t) b];

        const double absGatedLufs = kLufsOffset + 10.0 * std::log10 (energy / (double) total);
        r.thresholdLufs = absGatedLufs - relativeGateLu;

        // First bin whose centre lies above the relative threshold.
        int first = (int) std::floor ((r.thresholdLufs - kLowestLufs) / kBinWidth - 0.5) + 1;
        first = std::min (std::max (first, 0), kNumBins);

        double e = 0.0;
        uint64_t n = 0;
        for (int b = first; b < kNumBins; ++b)
        {
            e += energies[(size_t) b];
            n += counts[(size_t) b];
        }

        if (n == 0)
            return r;

        r.valid = true;
        r.firstBin = first;
        r.blocks = n;
        r.loudnessLufs = kLufsOffset + 10.0 * std::log10 (e / (double) n);
        return r;
    }

    double LoudnessHistogram::valueAtRank (int firstBin, uint64_t rank) const noexcept
    {
        uint64_t seen = 0;
        for (int b = firstBin; b < kNumBins; ++b)
        {
            seen += counts[(size_t) b];
            if (seen > rank)
                return binCentre (b);
        }
        return binCentre (kNumBins - 1);
    }
}
