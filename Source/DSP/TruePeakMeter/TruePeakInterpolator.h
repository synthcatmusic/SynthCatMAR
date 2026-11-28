#pragma once

#include <vector>

namespace synthcat::dsp
{
    /** Inter-sample ("true") peak estimator following the oversampling approach of ITU-R BS.1770 Annex 2.

        Oversampling factor (so that the oversampled rate is at least ~176 kHz):
            fs < 96 kHz   -> 4x      96 kHz <= fs < 192 kHz -> 2x      fs >= 192 kHz -> 1x (sample peak)
        The interpolation filter is our own design (BS.1770 gives an example filter, not a mandatory one):
        a Kaiser-windowed sinc (beta = 9) with cut-off at the INPUT Nyquist frequency, 49 taps per phase for
        4x and 65 for 2x. Its centre tap is exactly 1 and falls on a multiple of the factor, so phase 0 of the
        output reproduces the (delayed) input sample exactly and the reported true peak can never be lower
        than the sample peak. The measurement is delayed by getDelaySamples() input samples (24 for 4x);
        flush with that many zeros to see the very end of a file.

        process() allocates nothing. prepare() allocates. */
    class TruePeakInterpolator
    {
    public:
        struct Frame
        {
            float truePeak;         // max |interpolated| over the phases belonging to this input sample
            float delayedSample;    // |input sample| that corresponds to this frame (delayed by getDelaySamples())
        };

        static int factorForSampleRate (double sampleRate) noexcept
        {
            return sampleRate < 96000.0 ? 4 : (sampleRate < 192000.0 ? 2 : 1);
        }

        void prepare (double sampleRate);
        void reset() noexcept;

        Frame process (float x) noexcept
        {
            if (factor == 1)
            {
                const float a = x < 0.0f ? -x : x;
                return { a, a };
            }

            history[(size_t) pos] = x;
            history[(size_t) (pos + taps)] = x;
            if (++pos == taps) pos = 0;
            const float* w = history.data() + pos;           // oldest ... newest

            float peak = 0.0f;
            const float* c = coeffs.data();
            for (int k = 0; k < factor; ++k, c += taps)
            {
                float acc = 0.0f;
                for (int i = 0; i < taps; ++i)
                    acc += c[i] * w[i];
                peak = acc < 0.0f ? (-acc > peak ? -acc : peak) : (acc > peak ? acc : peak);
            }

            const float d = w[taps - 1 - delay];
            return { peak, d < 0.0f ? -d : d };
        }

        int getFactor() const noexcept       { return factor; }
        int getDelaySamples() const noexcept { return delay; }
        int getTapsPerPhase() const noexcept { return taps; }

    private:
        int factor = 4, taps = 49, delay = 24, pos = 0;
        std::vector<float> history;      // 2 * taps (duplicated so that a window is always contiguous)
        std::vector<float> coeffs;       // factor * taps, each phase stored oldest-sample-first
    };
}
