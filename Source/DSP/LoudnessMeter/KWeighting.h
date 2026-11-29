#pragma once

#include <cmath>
#include <complex>

namespace synthcat::dsp
{
    /** Normalised biquad (a0 = 1), transposed direct form II. */
    struct BiquadCoefficients
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    };

    struct KWeightingCoefficients
    {
        BiquadCoefficients shelf;       // stage 1: head-related high shelf (~ +4 dB above 2 kHz)
        BiquadCoefficients highPass;    // stage 2: RLB high-pass (revised low-frequency B-curve)
    };

    /** ITU-R BS.1770 K-weighting for any sample rate.
        The analogue prototype parameters below are the ones that reproduce the coefficient table printed in
        BS.1770 at 48 kHz (verified to 1e-15 in tools/reference/kweight_check.py and in the unit tests);
        other sample rates use the same prototype through the bilinear transform. */
    KWeightingCoefficients designKWeighting (double sampleRate) noexcept;

    /** |H(e^jw)| in dB; used by tests and documentation. */
    double magnitudeDb (const BiquadCoefficients& c, double frequencyHz, double sampleRate) noexcept;
    double kWeightingMagnitudeDb (const KWeightingCoefficients& c, double frequencyHz, double sampleRate) noexcept;

    /** Per-channel K-weighting filter. Double precision is required: the RLB poles sit at 0.99. */
    class KWeightingFilter
    {
    public:
        void prepare (double sampleRate) noexcept
        {
            coeffs = designKWeighting (sampleRate);
            reset();
        }

        void reset() noexcept { s1z1 = s1z2 = s2z1 = s2z2 = 0.0; }

        double process (double x) noexcept
        {
            const auto& a = coeffs.shelf;
            const double y1 = a.b0 * x + s1z1;
            s1z1 = a.b1 * x - a.a1 * y1 + s1z2;
            s1z2 = a.b2 * x - a.a2 * y1;

            const auto& b = coeffs.highPass;
            const double y2 = b.b0 * y1 + s2z1;
            s2z1 = b.b1 * y1 - b.a1 * y2 + s2z2;
            s2z2 = b.b2 * y1 - b.a2 * y2;
            return y2;
        }

        const KWeightingCoefficients& getCoefficients() const noexcept { return coeffs; }

    private:
        KWeightingCoefficients coeffs;
        double s1z1 = 0.0, s1z2 = 0.0, s2z1 = 0.0, s2z2 = 0.0;
    };
}
