#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace synthcat::dsp
{
    /** Inter-sample ("true") peak estimator following the oversampling approach of ITU-R BS.1770 Annex 2.

        Oversampling factor (so that the oversampled rate is at least ~176 kHz):
            fs < 96 kHz   -> 4x      96 kHz <= fs < 192 kHz -> 2x      fs >= 192 kHz -> 1x (sample peak)
        Kaiser-windowed sinc (beta = 3), cut-off at input Nyquist, with 161 / 129 taps including the
        integral phase. The exact delayed input is the integral phase and a lower bound on the result.
        Fractional phases use 160 / 128 in-support taps, normalised for unity at DC.
        The analysis delay is 80 samples at 4x, 64 at 2x, and zero at 1x.
        Flush the filter with zeros when measuring a finite file.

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

            const float delayed = std::abs (w[delay]);
            float peak = delayed;
            const auto phaseTaps = taps - 1;   // the oldest sample has zero weight in every fractional phase
            const float* c = coeffs.data();
            ++w;

            for (int k = 1; k < factor; ++k, c += phaseTaps)
            {
                float sum0 = 0.0f, sum1 = 0.0f, sum2 = 0.0f, sum3 = 0.0f;
                for (int i = 0; i < phaseTaps; i += 4)
                {
                    sum0 += c[i] * w[i];
                    sum1 += c[i + 1] * w[i + 1];
                    sum2 += c[i + 2] * w[i + 2];
                    sum3 += c[i + 3] * w[i + 3];
                }
                peak = std::max (peak, std::abs ((sum0 + sum1) + (sum2 + sum3)));
            }

            return { peak, delayed };
        }

        int getFactor() const noexcept       { return factor; }
        int getDelaySamples() const noexcept { return delay; }
        int getTapsPerPhase() const noexcept { return taps; }

    private:
        int factor = 1, taps = 1, delay = 0, pos = 0;
        std::vector<float> history;      // 2 * taps (duplicated so that a window is always contiguous)
        std::vector<float> coeffs;       // factor * taps, each phase stored oldest-sample-first
    };
}
