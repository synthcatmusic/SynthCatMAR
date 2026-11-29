#include "KWeighting.h"

namespace synthcat::dsp
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
    }

    KWeightingCoefficients designKWeighting (double fs) noexcept
    {
        KWeightingCoefficients out;

        {   // Stage 1: high shelf
            const double f0 = 1681.974450955533;
            const double G  = 3.999843853973347;           // dB
            const double Q  = 0.7071752369554196;
            const double K  = std::tan (kPi * f0 / fs);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;

            out.shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            out.shelf.b1 = 2.0 * (K * K - Vh) / a0;
            out.shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            out.shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            out.shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }

        {   // Stage 2: RLB high-pass
            const double f0 = 38.13547087602444;
            const double Q  = 0.5003270373238773;
            const double K  = std::tan (kPi * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;

            out.highPass.b0 = 1.0;
            out.highPass.b1 = -2.0;
            out.highPass.b2 = 1.0;
            out.highPass.a1 = 2.0 * (K * K - 1.0) / a0;
            out.highPass.a2 = (1.0 - K / Q + K * K) / a0;
        }

        return out;
    }

    double magnitudeDb (const BiquadCoefficients& c, double f, double fs) noexcept
    {
        const std::complex<double> z1 = std::polar (1.0, -2.0 * kPi * f / fs);
        const std::complex<double> z2 = z1 * z1;
        const auto num = c.b0 + c.b1 * z1 + c.b2 * z2;
        const auto den = 1.0 + c.a1 * z1 + c.a2 * z2;
        return 20.0 * std::log10 (std::abs (num / den));
    }

    double kWeightingMagnitudeDb (const KWeightingCoefficients& c, double f, double fs) noexcept
    {
        return magnitudeDb (c.shelf, f, fs) + magnitudeDb (c.highPass, f, fs);
    }
}
