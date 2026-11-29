#pragma once
#include "SaturationCore.h"
#include <array>

namespace synthcat::dsp
{
    struct SaturationTargets
    {
        double driveDb = 0.0, mix = 1.0, character = 0.0, intensity = 1.0, outputDb = 0.0;
    };

    struct SaturationFrame
    {
        double drive = 1.0, mix = 1.0, character = 0.0, intensity = 1.0, output = 1.0;
    };

    // Audio-thread owned. Supply a coherent target snapshot; no cross-thread sharing.
    // Advance once per sample frame, not once per channel. Prepare at the clock used
    // by the consumer (base or oversampled); do not change clock without reprepare.
    class SaturationControls final
    {
    public:
        static constexpr double rampSeconds = 0.020;
        void prepare (double rate, SaturationTargets initial = {}) noexcept
        {
            rate = std::isfinite (rate) && rate >= 8000 && rate <= 2000000 ? rate : 48000;
            length = static_cast<unsigned> (std::ceil (rate * rampSeconds));
            current = target = convert (initial);
            step.fill (0.0); remaining.fill (0);
        }
        void setTargets (SaturationTargets values) noexcept
        {
            const auto next = convert (values);
            for (std::size_t i = 0; i < next.size(); ++i)
            {
                if (next[i] == target[i]) continue;
                target[i] = next[i];
                remaining[i] = length;
                step[i] = (target[i] - current[i]) / static_cast<double> (length);
            }
        }
        SaturationFrame advance() noexcept
        {
            for (std::size_t i = 0; i < current.size(); ++i)
                if (remaining[i] != 0)
                {
                    if (--remaining[i] == 0) current[i] = target[i];
                    else current[i] += step[i];
                }
            return {current[0], current[1], current[2], current[3], current[4]};
        }
        unsigned rampSamples() const noexcept { return length; }
    private:
        using Values = std::array<double, 5>;
        static double bounded (double x, double lo, double hi, double fallback) noexcept
        {
            return std::isfinite (x) ? std::clamp (x, lo, hi) : fallback;
        }
        static Values convert (SaturationTargets p) noexcept
        {
            return {std::pow (10.0, bounded (p.driveDb, 0, 24, 0)/20),
                    bounded (p.mix, 0, 1, 1), bounded (p.character, -1, 1, 0),
                    bounded (p.intensity, 0, 1, 1),
                    std::pow (10.0, bounded (p.outputDb, -24, 12, 0)/20)};
        }
        Values current {1,1,0,1,1}, target {1,1,0,1,1}, step {};
        std::array<unsigned, 5> remaining {};
        unsigned length = 960;
    };

    // Fixed model within a stream. Character morphs to adjacent curves in the
    // Tube/Tape/Transformer/Clean cycle; intensity blends the nonlinear residual.
    // Frame must come from SaturationControls. Drive normalization preserves
    // small-signal slope; it is not loudness compensation.
    inline double controlledWet (double x, SaturationModel model, SaturationFrame p) noexcept
    {
        if (!std::isfinite (x) || std::abs (x) < 1e-30) return 0.0;
        x = std::clamp (x, -32.0, 32.0);
        const auto m = static_cast<unsigned> (model);
        if (m >= 4 || p.intensity == 0.0) return x;
        const double driven = x * p.drive;
        double y = saturate (driven, model);
        if (p.character != 0.0)
        {
            const auto adjacent = static_cast<SaturationModel> ((m + (p.character < 0 ? 3u : 1u)) % 4u);
            y += std::abs (p.character) * (saturate (driven, adjacent) - y);
        }
        return x + p.intensity * (y / p.drive - x);
    }

    // The caller must time-align dry and wet before mixing. Output gain applies
    // to both paths; mix=0 is not a plugin bypass when output != 1.
    inline double controlledMix (double dry, double wet, SaturationFrame p) noexcept
    {
        if (!std::isfinite (dry)) dry = 0.0;
        if (!std::isfinite (wet)) wet = 0.0;
        return p.output * ((1.0 - p.mix)*dry + p.mix*wet);
    }
}
