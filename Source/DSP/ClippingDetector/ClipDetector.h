#pragma once

#include <cstdint>

namespace synthcat::dsp
{
    /** Per-channel counters that distinguish SAMPLE clipping from INTER-SAMPLE overs.

        Definitions (threshold = user "over threshold", 0 dBFS by default):
          sample over        a sample with |x| >= threshold.
          clipped samples    number of such samples.
          clip events        number of runs of consecutive sample overs (a run counts once).
          inter-sample over  a sample whose own value is BELOW the threshold but whose interpolated
                             (true-peak) frame reaches or exceeds it; i.e. an over that exists only between
                             samples and that a sample-peak meter cannot see.
          inter-sample events  number of runs of consecutive inter-sample overs.
        Counters only observe the signal; they never modify it. */
    class ClipDetector
    {
    public:
        void reset() noexcept { *this = ClipDetector(); }

        /** `sampleAbs` is the current input sample; `framePeak` / `frameSampleAbs` come from the true-peak
            interpolator and refer to the (delayed) frame, so the inter-sample test compares like with like. */
        void update (float sampleAbs, float framePeak, float frameSampleAbs, float threshold) noexcept
        {
            if (sampleAbs >= threshold)
            {
                ++clippedSamples;
                if (! inSampleRun) ++clipEvents;
                inSampleRun = true;
            }
            else
                inSampleRun = false;

            if (framePeak >= threshold && frameSampleAbs < threshold)
            {
                ++interSampleOverSamples;
                if (! inInterSampleRun) ++interSampleOverEvents;
                inInterSampleRun = true;
            }
            else
                inInterSampleRun = false;
        }

        uint64_t clippedSamples = 0, clipEvents = 0;
        uint64_t interSampleOverSamples = 0, interSampleOverEvents = 0;

    private:
        bool inSampleRun = false, inInterSampleRun = false;
    };
}
