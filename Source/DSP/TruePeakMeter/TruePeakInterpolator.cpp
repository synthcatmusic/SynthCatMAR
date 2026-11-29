#include "TruePeakInterpolator.h"

#include <algorithm>
#include <cmath>

namespace synthcat::dsp
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;

        double besselI0 (double x) noexcept
        {
            double sum = 1.0, term = 1.0;
            const double q = x * x / 4.0;
            for (int k = 1; k < 80; ++k)
            {
                term *= q / ((double) k * (double) k);
                sum += term;
                if (term < 1.0e-18 * sum)
                    break;
            }
            return sum;
        }
    }

    void TruePeakInterpolator::prepare (double sampleRate)
    {
        factor = factorForSampleRate (sampleRate);
        delay = factor == 4 ? 80 : (factor == 2 ? 64 : 0);
        taps = 2 * delay + 1;
        pos = 0;

        const auto phaseTaps = taps - 1;
        coeffs.resize ((size_t) ((factor - 1) * phaseTaps));
        history.assign ((size_t) taps * 2, 0.0f);
        if (factor == 1)
            return;

        constexpr double beta = 3.0;
        const double i0beta = besselI0 (beta);
        std::vector<double> phaseCoefficients ((size_t) phaseTaps);
        for (int phase = 1; phase < factor; ++phase)
        {
            double gain = 0.0;
            for (int i = 0; i < phaseTaps; ++i)
            {
                const double t = (double) (phaseTaps - 1 - i - delay) + (double) phase / factor;
                const double sinc = std::sin (kPi * t) / (kPi * t);
                const double r = t / delay;
                const double win = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0beta;
                phaseCoefficients[(size_t) i] = sinc * win;
                gain += phaseCoefficients[(size_t) i];
            }
            for (int i = 0; i < phaseTaps; ++i)
                coeffs[(size_t) ((phase - 1) * phaseTaps + i)] = (float) (phaseCoefficients[(size_t) i] / gain);
        }
    }

    void TruePeakInterpolator::reset() noexcept
    {
        std::fill (history.begin(), history.end(), 0.0f);
        pos = 0;
    }
}
