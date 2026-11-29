#include "LoudnessMeter.h"

#include <algorithm>
#include <cmath>

namespace synthcat::dsp
{
    namespace
    {
        constexpr double kNegInf = -std::numeric_limits<double>::infinity();

        inline double toDb (double power) noexcept { return power > 0.0 ? 10.0 * std::log10 (power) : kNegInf; }

        /** NaN / Inf / absurd values must never reach the recursive filters (they would poison them forever). */
        inline float sanitise (float x) noexcept { return std::abs (x) <= 1.0e18f ? x : 0.0f; }
    }

    double LoudnessMeter::lufsFromEnergy (double z) noexcept
    {
        return z > 0.0 ? kLufsOffset + 10.0 * std::log10 (z) : kNegInf;
    }

    void LoudnessMeter::prepare (double sr, int channels)
    {
        sampleRate  = sr;
        numChannels = std::min (std::max (channels, 1), kMaxChannels);
        sliceLength = std::max (1, (int) std::lround (0.010 * sr));

        for (auto& f : filters)
            f.prepare (sr);

        kRing.assign ((size_t) kShortTermSlices * kMaxChannels, 0.0);
        rawRing.assign ((size_t) kShortTermSlices * kMaxChannels, 0.0);
        peakRing.assign ((size_t) kShortTermSlices, 0.0f);
        integratedGate.prepare();
        shortTermHistogram.prepare();
        prepared = true;
        reset();
    }

    void LoudnessMeter::reset() noexcept
    {
        for (auto& f : filters) f.reset();
        std::fill (kRing.begin(), kRing.end(), 0.0);
        std::fill (rawRing.begin(), rawRing.end(), 0.0);
        std::fill (peakRing.begin(), peakRing.end(), 0.0f);
        for (int c = 0; c < kMaxChannels; ++c) { kAcc[c] = rawAcc[c] = totalRaw[c] = 0.0; }
        slicePeak = 0.0f;
        sliceFill = 0;
        sliceCount = 0;
        totalSamples = 0;
        hopCompleted = false;
        integratedGate.reset();
        shortTermHistogram.reset();
        current = Readings();
    }

    void LoudnessMeter::process (const float* const* channels, int numSamples) noexcept
    {
        if (! prepared)
            return;

        for (int i = 0; i < numSamples; ++i)
        {
            for (int c = 0; c < numChannels; ++c)
            {
                const float x = sanitise (channels[c][i]);
                const double xd = (double) x;
                const double k = filters[c].process (xd);
                kAcc[c]   += k * k;
                rawAcc[c] += xd * xd;
                slicePeak = std::max (slicePeak, std::abs (x));
            }

            if (++sliceFill == sliceLength)
                finishSlice();
        }
    }

    double LoudnessMeter::windowEnergy (int slices) const noexcept
    {
        const double samples = (double) slices * (double) sliceLength;
        double z = 0.0;
        for (int c = 0; c < numChannels; ++c)
        {
            double sum = 0.0;
            for (int j = 0; j < slices; ++j)
                sum += kRing[(size_t) ((sliceCount - 1 - (uint64_t) j) % kShortTermSlices) * kMaxChannels + (size_t) c];
            z += sum / samples;                       // channel weight 1.0
        }
        return z;
    }

    double LoudnessMeter::windowRaw (int slices, int c) const noexcept
    {
        double sum = 0.0;
        for (int j = 0; j < slices; ++j)
            sum += rawRing[(size_t) ((sliceCount - 1 - (uint64_t) j) % kShortTermSlices) * kMaxChannels + (size_t) c];
        return sum / ((double) slices * (double) sliceLength);
    }

    void LoudnessMeter::finishSlice() noexcept
    {
        const size_t idx = (size_t) (sliceCount % kShortTermSlices);
        for (int c = 0; c < numChannels; ++c)
        {
            kRing[idx * kMaxChannels + (size_t) c]   = kAcc[c];
            rawRing[idx * kMaxChannels + (size_t) c] = rawAcc[c];
            totalRaw[c] += rawAcc[c];
            kAcc[c] = rawAcc[c] = 0.0;
        }
        peakRing[idx] = slicePeak;
        slicePeak = 0.0f;
        sliceFill = 0;
        ++sliceCount;
        totalSamples += (uint64_t) sliceLength;

        Readings& r = current;
        r.elapsedSeconds = (double) (sliceCount * (uint64_t) sliceLength) / sampleRate;

        // ---- momentary (400 ms) ------------------------------------------------------------------
        double zM = 0.0, zS = 0.0;
        if (sliceCount >= (uint64_t) kMomentarySlices)
        {
            zM = windowEnergy (kMomentarySlices);
            r.momentaryValid = true;
            r.momentaryLufs = lufsFromEnergy (zM);
            r.momentaryMaxLufs = std::max (r.momentaryMaxLufs, r.momentaryLufs);
            for (int c = 0; c < numChannels; ++c)
                r.rms400Db[c] = toDb (windowRaw (kMomentarySlices, c));
        }

        // ---- short-term (3 s) -----------------------------------------------------------------------
        if (sliceCount >= (uint64_t) kShortTermSlices)
        {
            zS = windowEnergy (kShortTermSlices);
            r.shortTermValid = true;
            r.shortTermLufs = lufsFromEnergy (zS);
            r.shortTermMaxLufs = std::max (r.shortTermMaxLufs, r.shortTermLufs);

            double raw = 0.0;
            for (int c = 0; c < numChannels; ++c)
                raw += windowRaw (kShortTermSlices, c);
            r.rms3sDb = toDb (raw / numChannels);

            float peak = 0.0f;
            for (float p : peakRing) peak = std::max (peak, p);
            r.samplePeak3sDb = peak > 0.0f ? 20.0 * std::log10 ((double) peak) : kNegInf;
        }

        // ---- RMS since reset ---------------------------------------------------------------------------
        {
            double raw = 0.0;
            for (int c = 0; c < numChannels; ++c) raw += totalRaw[c];
            r.rmsIntegratedDb = toDb (raw / ((double) totalSamples * numChannels));
        }

        // ---- gating blocks and loudness range: every 100 ms ------------------------------------------
        if (sliceCount % kSlicesPerHop != 0)
            return;

        hopCompleted = true;

        if (sliceCount >= (uint64_t) kMomentarySlices)
        {
            const double lk = lufsFromEnergy (zM);
            if (lk > kAbsoluteGateLufs)
                integratedGate.add (zM);

            const auto g = integratedGate.measure();
            r.integratedGateExact = g.exact;
            r.integratedValid = g.blocks != 0;
            r.integratedLufs = lufsFromEnergy (g.meanSquare);
        }

        if (sliceCount >= (uint64_t) kShortTermSlices)
        {
            const double ls = lufsFromEnergy (zS);
            if (ls >= kAbsoluteGateLufs)
                shortTermHistogram.add (ls, zS);

            const auto g = shortTermHistogram.gatedMean (kRangeRelativeGateLu);
            r.rangeValid = g.valid;
            r.rangeStable = r.elapsedSeconds >= kRangeStableSeconds;

            if (g.valid)
            {
                // Tech 3342 (MATLAB reference): sorted(round((n-1)*P/100 + 1)), 1-based.
                const double n = (double) g.blocks;
                const auto lowRank  = (uint64_t) std::floor ((n - 1.0) * 0.10 + 0.5);
                const auto highRank = (uint64_t) std::floor ((n - 1.0) * 0.95 + 0.5);
                r.loudnessRangeLu = shortTermHistogram.valueAtRank (g.firstBin, highRank)
                                  - shortTermHistogram.valueAtRank (g.firstBin, lowRank);
            }
            else
                r.loudnessRangeLu = 0.0;
        }
    }
}
