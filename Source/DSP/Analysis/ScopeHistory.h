#pragma once

#include "AnalysisDisplay.h"

namespace synthcat::dsp
{
    // GUI-thread-only bounded history. Coordinates remain in original M/S units.
    class ScopeHistory
    {
    public:
        static constexpr std::size_t capacity = 8;
        static constexpr double lifetimeMs = 350.0;
        struct Entry { ScopeTrace trace; double timeMs = 0.0; };

        void clear() noexcept { next = used = 0; }
        void push (const ScopeTrace& trace, double now) noexcept
        {
            if (!std::isfinite (now) || trace.count == 0) return;
            if (used != 0 && now < entries[(next+capacity-1)%capacity].timeMs) clear();
            entries[next] = { trace, now };
            next = (next+1)%capacity;
            used = std::min (used+1, capacity);
        }
        std::size_t size() const noexcept { return used; }
        const Entry& at (std::size_t i) const noexcept { return entries[(next+capacity-used+i)%capacity]; }
        static float opacity (double ageMs) noexcept
        {
            if (!std::isfinite (ageMs) || ageMs < 0.0 || ageMs >= lifetimeMs) return 0.0f;
            return static_cast<float> (0.65*std::exp (-ageMs/100.0));
        }
        float autoGain (double now) const noexcept
        {
            float peak = 0.0f;
            for (std::size_t i = 0; i < used; ++i)
            {
                const auto& entry = at (i);
                if (opacity (now-entry.timeMs) == 0.0f) continue;
                for (std::size_t k = 0; k < std::min (entry.trace.count, ScopeTrace::capacity); ++k)
                {
                    const auto p = entry.trace.points[k];
                    if (std::isfinite (p.side) && std::isfinite (p.mid))
                        peak = std::max (peak, std::max (std::abs (p.side), std::abs (p.mid)));
                }
            }
            return peak > 0.0f ? std::clamp (0.85f/peak, 1.0f, 16.0f) : 1.0f;
        }
    private:
        std::array<Entry, capacity> entries {};
        std::size_t next = 0, used = 0;
    };
}
