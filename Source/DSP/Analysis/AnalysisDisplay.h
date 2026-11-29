#pragma once

#include "AnalysisCore.h"
#include <array>

namespace synthcat::dsp
{
    struct ScopePoint { float side = 0.0f, mid = 0.0f; };
    struct ScopeTrace
    {
        static constexpr std::size_t capacity = 1024;
        std::array<ScopePoint, capacity> points {};
        std::size_t count = 0;
    };

    // Consecutive samples, not periodic decimation (which could alias a tone into a dot).
    // Fixed full-scale M/S convention: L-only leans left, R-only leans right.
    inline void makeScopeTrace (ScopeTrace& out, const float* l, const float* r, std::size_t count) noexcept
    {
        out.count = l == nullptr ? 0 : std::min (count, ScopeTrace::capacity);
        const auto start = count - out.count;
        for (std::size_t i = 0; i < out.count; ++i)
        {
            const double a = analysisSample (l[start+i]);
            const double b = r != nullptr ? analysisSample (r[start+i]) : a;
            out.points[i] = { static_cast<float> ((b-a)*0.5), static_cast<float> ((a+b)*0.5) };
        }
    }

    // Display-only fractional-octave mean of bin powers. A sum tree avoids subtracting
    // large nearly equal prefix sums when a loud tone is followed by a quiet region.
    // Build/query exclusively on the GUI thread; DC is excluded from all means.
    class OctaveSmoother
    {
    public:
        void prepare (const float* db, std::size_t count, int divisions)
        {
            n = db != nullptr ? count : 0;
            ratio = divisions > 0 ? std::exp2 (0.5/static_cast<double> (divisions)) : 1.0;
            leaves = 1;
            while (leaves < n) leaves *= 2;
            tree.assign (2*leaves, 0.0);
            for (std::size_t k = 1; k < n; ++k)
            {
                const double v = std::isfinite (db[k]) ? std::clamp (static_cast<double> (db[k]), -160.0, 800.0) : -160.0;
                tree[leaves+k] = std::pow (10.0, v/10.0);
            }
            for (std::size_t k = leaves-1; k > 0; --k) tree[k] = tree[2*k]+tree[2*k+1];
        }

        double value (std::size_t k) const noexcept
        {
            if (k == 0 || k >= n) return SpectrumAnalysis::floorDb;
            const auto lo = std::max<std::size_t> (1, std::min (k, static_cast<std::size_t> (std::ceil (static_cast<double> (k)/ratio))));
            const auto hi = std::min (n-1, std::max (k, static_cast<std::size_t> (std::floor (static_cast<double> (k)*ratio))));
            double sum = 0.0;
            for (auto a = leaves+lo, b = leaves+hi+1; a < b; a /= 2, b /= 2)
            {
                if (a%2 != 0) sum += tree[a++];
                if (b%2 != 0) sum += tree[--b];
            }
            return 10.0*std::log10 (std::max (sum/static_cast<double> (hi-lo+1), 1.0e-16));
        }

    private:
        std::vector<double> tree;
        std::size_t leaves = 1, n = 0;
        double ratio = 1.0;
    };
}
