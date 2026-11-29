#pragma once

#include <cstdint>
#include <limits>
#include <vector>

#include "IntegratedLoudnessGate.h"
#include "KWeighting.h"
#include "LoudnessHistogram.h"

namespace synthcat::dsp
{
    /** ITU-R BS.1770 (Annex 1, mono/stereo) / EBU R 128 / EBU Tech 3341 / EBU Tech 3342 loudness meter.

        Signal flow per channel:  K-weighting -> squared -> summed in 10 ms slices.
        All windows are built from those slices, so every reading is independent of the host block size:
          Momentary   400 ms sliding rectangular window, not gated          (Tech 3341 sec. 2.2)
          Short-term  3 s sliding rectangular window, not gated             (Tech 3341 sec. 2.2)
          Integrated  400 ms gating blocks, 75 % overlap (100 ms hop); absolute gate -70 LUFS,
                      relative gate -10 LU below the absolute-gated mean    (BS.1770, Tech 3341 sec. 2.3)
          LRA         short-term values every 100 ms; absolute gate -70 LUFS, relative gate -20 LU,
                      95th - 10th percentile                                (Tech 3342)
        Channel weights: 1.0 for every channel (mono = a single centre channel; L/R = 1.0 each). A mono
        source measured on one channel reads 3.01 LU lower than the same signal fed to both L and R.

        Real-time safety: process() never allocates or locks. prepare() allocates (message thread). */
    class LoudnessMeter
    {
    public:
        static constexpr int    kMaxChannels      = 2;
        static constexpr int    kSlicesPerHop     = 10;     // 100 ms
        static constexpr int    kMomentarySlices  = 40;     // 400 ms
        static constexpr int    kShortTermSlices  = 300;    // 3 s
        static constexpr double kLufsOffset       = -0.691;
        static constexpr double kAbsoluteGateLufs = -70.0;
        static constexpr double kRangeRelativeGateLu      = 20.0;
        static constexpr double kRangeStableSeconds       = 60.0;   // Tech 3341 sec. 2.4

        struct Readings
        {
            static constexpr double kNoValue = -std::numeric_limits<double>::infinity();

            bool   momentaryValid = false, shortTermValid = false, integratedValid = false, rangeValid = false;
            bool   integratedGateExact = true;            // false after pooling new block energies
            bool   rangeStable = false;                       // false during the first 60 s after reset
            double momentaryLufs = kNoValue, shortTermLufs = kNoValue, integratedLufs = kNoValue;
            double loudnessRangeLu = 0.0;
            double momentaryMaxLufs = kNoValue, shortTermMaxLufs = kNoValue;
            double rms400Db[kMaxChannels] = { kNoValue, kNoValue };   // unweighted, per channel
            double rms3sDb = kNoValue, rmsIntegratedDb = kNoValue;    // unweighted, mean of channel powers
            double samplePeak3sDb = kNoValue;                         // largest |sample| in the last 3 s
            double elapsedSeconds = 0.0;
        };

        void prepare (double sampleRate, int numChannels);       // allocates
        void reset() noexcept;
        void process (const float* const* channels, int numSamples) noexcept;

        /** Samples that can still be processed before the next 100 ms gating-hop boundary. */
        int  samplesUntilNextHop() const noexcept
        {
            return (kSlicesPerHop - (int) (sliceCount % kSlicesPerHop)) * sliceLength - sliceFill;
        }

        /** True once after a call to process() in which a hop boundary was passed. */
        bool consumeHopCompleted() noexcept { const bool h = hopCompleted; hopCompleted = false; return h; }

        const Readings& readings() const noexcept { return current; }
        double getSampleRate() const noexcept { return sampleRate; }
        int    getNumChannels() const noexcept { return numChannels; }
        int    getSliceLength() const noexcept { return sliceLength; }

        static double lufsFromEnergy (double z) noexcept;

    private:
        void finishSlice() noexcept;
        double windowEnergy (int slices) const noexcept;          // weighted mean-square sum z
        double windowRaw (int slices, int channel) const noexcept; // unweighted mean-square of one channel

        double sampleRate = 48000.0;
        int    numChannels = 2;
        int    sliceLength = 480;
        int    sliceFill = 0;
        uint64_t sliceCount = 0;                // completed slices since reset
        bool   hopCompleted = false;
        bool   prepared = false;

        KWeightingFilter filters[kMaxChannels];
        double kAcc[kMaxChannels] {}, rawAcc[kMaxChannels] {};
        float  slicePeak = 0.0f;

        std::vector<double> kRing, rawRing;     // [slice][channel], 300 slices
        std::vector<float>  peakRing;
        double totalRaw[kMaxChannels] {};
        uint64_t totalSamples = 0;

        IntegratedLoudnessGate integratedGate;  // integrated loudness
        LoudnessHistogram shortTermHistogram;   // loudness range

        Readings current;
    };
}
