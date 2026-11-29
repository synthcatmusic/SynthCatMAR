#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace synthcat::dsp
{
    enum class SaturationModel : std::uint32_t { Tube, Tape, Transformer, Clean };

    // Memoryless, normalized small-signal transfer curves. Not circuit emulations.
    // Finite inputs are bounded before evaluation; nonfinite inputs become silence.
    inline double saturate (double x, SaturationModel model) noexcept
    {
        if (!std::isfinite (x)) return 0.0;
        x = std::clamp (x, -32.0, 32.0);
        if (std::abs (x) < 1e-30) return 0.0;
        switch (model)
        {
            case SaturationModel::Tube:
            {
                // tanh(x+b)-tanh(b), normalized by sech^2(b), using addition identity.
                // This form avoids catastrophic cancellation near zero.
                constexpr double bias = 0.35; // tanh(b), not b itself
                const double t = std::tanh (x);
                return t / (1.0 + bias*t);
            }
            case SaturationModel::Tape:
                return std::atan (x);
            case SaturationModel::Transformer:
                return 0.65*x/std::sqrt (1.0+4.0*x*x) + 0.35*x/std::sqrt (1.0+0.25*x*x);
            case SaturationModel::Clean:
            {
                const double square = x*x;
                return x/std::sqrt (std::sqrt (1.0+square*square));
            }
        }
        return x; // invalid selector: sanitized dry input
    }

    // Caller owns the buffer; no allocations, locks, I/O or internal state.
    // Fixed model for this call. No smoothing or oversampling at this stage.
    inline void saturateBlock (float* samples, std::size_t count, SaturationModel model) noexcept
    {
        if (samples == nullptr) return;
        for (std::size_t i = 0; i < count; ++i)
            samples[i] = static_cast<float> (saturate (samples[i], model));
    }
}
