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

        if (factor == 1)
        {
            taps = 1; delay = 0; pos = 0;
            history.assign (2, 0.0f);
            coeffs.clear();
            return;
        }

        const int tapsHalf = factor == 4 ? 24 : 32;            // T/2 ; prototype has factor*T + 1 taps
        const int T = 2 * tapsHalf;
        taps  = T + 1;
        delay = tapsHalf;

        const int length = factor * T + 1;
        const double centre = 0.5 * (double) (length - 1);
        const double beta = 9.0;
        const double i0beta = besselI0 (beta);

        std::vector<double> proto ((size_t) factor * (size_t) taps, 0.0);
        double sum = 0.0;
        for (int m = 0; m < length; ++m)
        {
            const double t = ((double) m - centre) / (double) factor;
            const double sinc = std::abs (t) < 1.0e-12 ? 1.0 : std::sin (kPi * t) / (kPi * t);
            const double r = 2.0 * (double) m / (double) (length - 1) - 1.0;
            const double win = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0beta;
            proto[(size_t) m] = sinc * win;
            sum += proto[(size_t) m];
        }
        for (auto& v : proto)                                   // unity DC gain per phase
            v *= (double) factor / sum;

        // phase k, tap j (j = 0 is the newest input sample): proto[k + j*factor]; stored oldest-first
        coeffs.assign ((size_t) factor * (size_t) taps, 0.0f);
        for (int k = 0; k < factor; ++k)
            for (int i = 0; i < taps; ++i)
                coeffs[(size_t) k * (size_t) taps + (size_t) i] = (float) proto[(size_t) (k + (taps - 1 - i) * factor)];

        history.assign ((size_t) taps * 2, 0.0f);
        pos = 0;
    }

    void TruePeakInterpolator::reset() noexcept
    {
        std::fill (history.begin(), history.end(), 0.0f);
        pos = 0;
    }
}
