#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace synthcat::dsp
{
    inline constexpr double saturationPi = 3.14159265358979323846;
    inline double compensationRate (double rate) noexcept
    {
        return std::isfinite (rate) && rate >= 8000 && rate <= 2000000 ? rate : 48000;
    }

    // One instance per channel; prepare/reset only while quiescent.
    class SaturationDcBlocker final
    {
    public:
        void prepare (double rate) noexcept
        {
            const double k = std::tan (saturationPi * 2.0 / compensationRate (rate));
            b = 1.0 / (1.0 + k);
            a = (1.0 - k) / (1.0 + k);
            reset();
        }
        void reset() noexcept { previousInput = previousOutput = 0.0; }
        double process (double x) noexcept
        {
            x = std::isfinite (x) ? std::clamp (x, -64.0, 64.0) : 0.0;
            if (std::abs (x) < 1e-30) x = 0.0;
            double y = b * (x - previousInput) + a * previousOutput;
            if (std::abs (y) < 1e-30) y = 0.0;
            previousInput = x;
            previousOutput = y;
            return y;
        }
    private:
        double a = 0.0, b = 0.0, previousInput = 0.0, previousOutput = 0.0;
    };

    inline constexpr double minCompensationGain = 0.251188643150958;
    inline constexpr double maxCompensationGain = 3.981071705534972;

    // Offline/control-thread calibration ONLY. Shape is the fixed wet transfer
    // before output gain, DC block and mixing. Reference: peak 0.5 sine, AC RMS.
    // No claim of program loudness equivalence. Invalid/silent reference => unity.
    template<class Shape>
    double referenceCompensation (const Shape& shape)
    {
        constexpr unsigned n = 1024;
        double mean = 0.0, m2 = 0.0;
        for (unsigned i = 0; i < n; ++i)
        {
            const double y = shape (0.5 * std::sin (2.0 * saturationPi * i / n));
            if (!std::isfinite (y) || std::abs (y) > 64.0) return 1.0;
            const double delta = y - mean;
            mean += delta / (i + 1u);
            m2 += delta * (y - mean);
        }
        const double variance = m2 / n;
        if (variance < 1e-16) return 1.0;
        return std::clamp (std::sqrt (0.125 / variance), minCompensationGain, maxCompensationGain);
    }

    // Audio-thread owned. Supply precomputed scalar targets; advance once per
    // sample frame, sharing the returned coefficient across all channels.
    class SaturationGainCompensation final
    {
    public:
        void prepare (double rate, bool enabled = false, double gain = 1.0) noexcept
        {
            length = static_cast<unsigned> (std::ceil (0.05 * compensationRate (rate)));
            current = target = boundedGain (enabled, gain); step = 0.0; remaining = 0;
        }
        void setTarget (bool enabled, double gain) noexcept
        {
            const double next = boundedGain (enabled, gain);
            if (next == target) return;
            target = next; remaining = length;
            step = (target - current) / length;
        }
        double advance() noexcept
        {
            if (remaining != 0)
            {
                if (--remaining == 0) current = target;
                else current += step;
            }
            return current;
        }
        unsigned rampSamples() const noexcept { return length; }
    private:
        static double boundedGain (bool enabled, double gain) noexcept
        {
            return enabled && std::isfinite (gain) && gain > 0.0
                ? std::clamp (gain, minCompensationGain, maxCompensationGain) : 1.0;
        }
        double current = 1.0, target = 1.0, step = 0.0;
        unsigned length = 2400, remaining = 0;
    };
}
