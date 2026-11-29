#pragma once
#include "SaturationCore.h"
#include <array>

namespace synthcat::dsp
{
    // 129-tap halfband, Kaiser beta=9, centre=0.5, odd taps normalized to sum 0.5.
    // First 32 odd taps; the remaining 32 are their mirror image.
    inline constexpr std::array<double, 32> saturationHalfband {{
        -8.0094377080794516e-06, 1.8668359685889391e-05, -3.6015769772966689e-05, 6.2530550907943572e-05,
        -0.00010123092022165336, 0.00015572433251939485, -0.00023025400879618952, 0.00032974259614125995,
        -0.00045983456571385933, 0.00062694044524724943, -0.00083828798582565045, 0.0011019880728396409,
        -0.0014271269170136557, 0.0018239013063757168, -0.0023038212978943894, 0.0028800160862013516,
        -0.0035676963348065184, 0.0043848542868798954, -0.0053533293064436877, 0.006500445860131307,
        -0.007861572164318105, 0.0094842098442330831, -0.011434735421774228, 0.01380996563736878,
        -0.01675803169215985, 0.020518564071279787, -0.025506734441132488, 0.032509337215436106,
        -0.043216938849171146, 0.062033015292803834, -0.10511924993501813, 0.31798296508971935
    }};

    enum class SaturationFactor { x2 = 2, x4 = 4, x8 = 8 };

    // One instance per channel. Configure/reset only when processing is quiescent.
    // Fixed factor and model during a stream; switching requires future transition logic.
    // All storage is owned inline; no allocations, locks or buffering of host blocks.
    class SaturationOversampling final
    {
    public:
        explicit SaturationOversampling (SaturationFactor factor) noexcept
            : stages (factor == SaturationFactor::x8 ? 3u : factor == SaturationFactor::x4 ? 2u : 1u) {}

        unsigned factor() const noexcept { return 1u << stages; }
        unsigned latencySamples() const noexcept { return 128u - (128u >> stages); }
        void reset() noexcept { state = {}; }

        double processSample (double input, SaturationModel model) noexcept
        {
            return run<0> (sanitize (input), [model](double x) noexcept { return saturate (x, model); });
        }

        // Caller-supplied memoryless shape, invoked at each high-rate sample.
        // Shape must be noexcept, bounded and audio-thread safe.
        template<class Shape>
        double processShapedSample (double input, const Shape& shape) noexcept
        {
            return run<0> (sanitize (input), shape);
        }

        // Diagnostic linear round trip, not a bypass implementation. Reset before switching.
        double processLinearSample (double input) noexcept
        {
            return run<0> (sanitize (input), [](double x) noexcept { return x; });
        }

        void processBlock (float* samples, std::size_t count, SaturationModel model) noexcept
        {
            if (samples == nullptr) return;
            for (std::size_t i = 0; i < count; ++i)
                samples[i] = static_cast<float> (processSample (samples[i], model));
        }

    private:
        static double sanitize (double x) noexcept
        {
            return std::isfinite (x) && std::abs (x) >= 1e-30 ? std::clamp (x, -32.0, 32.0) : 0.0;
        }
        // A mirrored 64-sample ring exposes a contiguous reversed history.
        // Each phase has its own ring; zero-stuffed samples need no storage.
        struct PhaseDelay
        {
            std::array<double, 128> values {};
            unsigned head = 0;
            void push (double x) noexcept
            {
                head = (head + 1u) & 63u;
                const double v = std::abs (x) < 1e-30 ? 0.0 : x;
                values[head] = values[head+64u] = v;
            }
            double at (unsigned lag) const noexcept { return values[head+64u-lag]; }
            double odd() const noexcept
            {
                const auto* newest = values.data()+head+64u;
                double sum = 0.0;
                for (unsigned i = 0; i < saturationHalfband.size(); ++i)
                    sum += saturationHalfband[i] * (newest[-static_cast<int>(i)] + newest[-static_cast<int>(63u-i)]);
                return sum;
            }
        };
        struct Stage { PhaseDelay up, evenDown, oddDown; };
        std::array<Stage, 3> state {};
        const unsigned stages;

        template<unsigned depth, class Shape>
        double run (double x, const Shape& shape) noexcept
        {
            if constexpr (depth == 3) return shape (x);
            else
            {
                if (depth == stages) return shape (x);
                auto& s = state[depth];
                // Centre at lag 64 on the high-rate grid = 32 base samples.
                // Odd taps address base-rate lags i and 63-i, exactly as before.
                s.up.push (x);
                const double even = run<depth+1u> (s.up.at (32u), shape);
                const double odd = run<depth+1u> (2.0*s.up.odd(), shape);
                s.evenDown.push (even);
                // Retain even decimation phase. Odd history ends one high-rate
                // sample before the current even output; push current odd last.
                const double y = 0.5*s.evenDown.at (32u) + s.oddDown.odd();
                s.oddDown.push (odd);
                return std::abs (y) < 1e-30 ? 0.0 : y;
            }
        }
    };
}
