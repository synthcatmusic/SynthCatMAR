#pragma once
#include <cstdint>

namespace synthcat::state
{
    // UI preferences only, separate from automation and temporary audition.
    struct DisplayPreferences
    {
        int source = 1, octave = 1, zoom = 1;
        bool hold = false, trails = true, scope = false;

        DisplayPreferences sanitised() const noexcept
        {
            auto p = *this;
            if (p.source < 1 || p.source > 3 || (p.scope && p.source == 3)) p.source = 1;
            if (p.octave != 1 && p.octave != 3 && p.octave != 6 && p.octave != 12) p.octave = 1;
            if (p.zoom < 1 || p.zoom > 6) p.zoom = 1;
            return p;
        }

        std::uint32_t pack() const noexcept
        {
            const auto p = sanitised();
            return static_cast<std::uint32_t> (p.source | (p.octave << 2) | (p.zoom << 6)
                | (p.hold ? 1 << 9 : 0) | (p.trails ? 1 << 10 : 0) | (p.scope ? 1 << 11 : 0));
        }

        static DisplayPreferences unpack (std::uint32_t bits) noexcept
        {
            DisplayPreferences p;
            p.source = static_cast<int> (bits & 3u);
            p.octave = static_cast<int> ((bits >> 2) & 15u);
            p.zoom = static_cast<int> ((bits >> 6) & 7u);
            p.hold = (bits & (1u << 9)) != 0;
            p.trails = (bits & (1u << 10)) != 0;
            p.scope = (bits & (1u << 11)) != 0;
            return p.sanitised();
        }
    };

    struct AnalysisSettings
    {
        int fftSize = 4096, window = 0;
        bool smooth = false, analysisVisible = false;
        DisplayPreferences display;

        AnalysisSettings sanitised() const noexcept
        {
            auto p = *this;
            if (p.fftSize < 1024 || p.fftSize > 32768 || (p.fftSize & (p.fftSize-1)) != 0) p.fftSize = 4096;
            if (p.window < 0 || p.window > 3) p.window = 0;
            p.display = p.display.sanitised();
            return p;
        }
    };
}
