#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace synthcat::dsp
{
    enum class MonitorMode : std::uint32_t { Stereo = 0, Mid = 1, Side = 2 };
    inline bool validMonitorMode (MonitorMode mode) noexcept
    { return static_cast<std::uint32_t> (mode) <= 2u; }

    // Audio-thread-only, allocation-free monitor matrix. Side solo is dual mono
    // (L-R)/2, NOT the antiphase stereo reconstruction (S,-S).
    class MonitorMatrix
    {
    public:
        void prepare (double rate) noexcept
        {
            ramp = static_cast<std::uint32_t> (std::clamp (std::isfinite (rate) ? rate*0.02 : 1.0, 1.0, 1000000.0));
            reset();
        }
        void reset() noexcept
        { mid = side = midStep = sideStep = 0.0; remaining = 0; target = MonitorMode::Stereo; }
        bool active() const noexcept
        { return target != MonitorMode::Stereo || remaining != 0; }

        void process (float* l, float* r, int count, MonitorMode mode) noexcept
        {
            if (l == nullptr || r == nullptr) { reset(); return; }
            if (!validMonitorMode (mode)) mode = MonitorMode::Stereo;
            if (mode != target)
            {
                target = mode; remaining = ramp;
                midStep = ((mode == MonitorMode::Mid ? 1.0 : 0.0)-mid)/ramp;
                sideStep = ((mode == MonitorMode::Side ? 1.0 : 0.0)-side)/ramp;
            }
            if (!active()) return; // bit-identical stereo path
            for (int i = 0; i < count; ++i)
            {
                if (remaining != 0)
                {
                    mid += midStep; side += sideStep;
                    if (--remaining == 0)
                    {
                        mid = target == MonitorMode::Mid ? 1.0 : 0.0;
                        side = target == MonitorMode::Side ? 1.0 : 0.0;
                    }
                }
                if (!active()) break;
                const double a = l[i], b = r[i];
                const double audition = mid*(a+b)*0.5 + side*(a-b)*0.5;
                const double dry = 1.0-mid-side;
                l[i] = static_cast<float> (dry*a+audition);
                r[i] = static_cast<float> (dry*b+audition);
            }
        }
    private:
        std::uint32_t ramp = 1, remaining = 0;
        double mid = 0.0, side = 0.0, midStep = 0.0, sideStep = 0.0;
        MonitorMode target = MonitorMode::Stereo;
    };
}
