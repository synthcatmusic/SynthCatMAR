#pragma once

#include <cstdint>
#include <vector>

namespace synthcat::dsp
{
    /** Fixed-memory store of gating-block (or short-term) loudness values.

        Why a histogram: BS.1770 integrated loudness needs the relative threshold to be recomputed from
        ALL stored block loudness values every time the reading is updated, and a session may last hours.
        Storing every block would grow without bound (an allocation in the audio thread). Instead each
        block is binned by its loudness in 0.01 LU bins, and every bin keeps both the number of blocks and
        the exact sum of their mean-square energies:
          * the mean that forms the result uses the EXACT energy sums (no quantisation of energies),
          * only the position of the gate edges is quantised to 0.01 LU (a block within 0.005 LU of a
            threshold may be classified on the other side, shifting the result by far less than 0.001 LU).
        Range: -70 LUFS (absolute gate) to +40 LUFS. Louder blocks are clamped into the last bin. */
    class LoudnessHistogram
    {
    public:
        static constexpr double kLowestLufs = -70.0;
        static constexpr double kBinWidth   = 0.01;
        static constexpr int    kNumBins    = 11000;
        static constexpr double kLufsOffset = -0.691;

        void prepare() { counts.assign ((size_t) kNumBins, 0u); energies.assign ((size_t) kNumBins, 0.0); reset(); }

        void reset() noexcept
        {
            std::fill (counts.begin(), counts.end(), 0u);
            std::fill (energies.begin(), energies.end(), 0.0);
            total = 0;
        }

        /** `loudnessLufs` must already have passed the caller's absolute gate. `meanSquare` is the weighted
            mean-square sum z of the block, so that loudnessLufs = -0.691 + 10 log10(z). */
        void add (double loudnessLufs, double meanSquare) noexcept;

        uint64_t getCount() const noexcept { return total; }

        struct GatedMean
        {
            bool     valid = false;
            double   loudnessLufs = 0.0;     // mean of the blocks above the relative gate, in LUFS
            double   thresholdLufs = 0.0;    // relative gate that was applied
            int      firstBin = 0;           // first bin above the relative gate
            uint64_t blocks = 0;             // blocks above the relative gate
        };

        /** Two-stage gating of what is stored: mean over all stored blocks -> relative threshold at
            (mean - relativeGateLu) -> mean over the blocks above that threshold. */
        GatedMean gatedMean (double relativeGateLu) const noexcept;

        /** Loudness (bin centre) of the k-th smallest stored value among bins >= firstBin (k is 0-based). */
        double valueAtRank (int firstBin, uint64_t rank) const noexcept;

        static double binCentre (int bin) noexcept { return kLowestLufs + (bin + 0.5) * kBinWidth; }

    private:
        std::vector<uint32_t> counts;
        std::vector<double>   energies;
        uint64_t total = 0;
    };
}
