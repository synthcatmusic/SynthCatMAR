#pragma once

#include <algorithm>
#include <cmath>

namespace synthcat::dynamics
{
// Standalone, single detector lane. Audio routing and automation are separate.
struct CompressorSettings
{
    double thresholdDb = -18.0;
    double ratio = 2.0;
    double kneeDb = 6.0;
    double attackMs = 10.0;
    double releaseMs = 100.0;
};

class CompressorCore
{
public:
    CompressorCore() noexcept { configure(48000.0, {}); }

    // Call on the owning thread; keeps envelope state. Not a concurrent API.
    void configure(double sampleRate, CompressorSettings s) noexcept
    {
        sampleRate = bounded(sampleRate, 8000.0, 384000.0, 48000.0);
        settings.thresholdDb = bounded(s.thresholdDb, -80.0, 0.0, -18.0);
        settings.ratio = bounded(s.ratio, 1.0, 40.0, 2.0);
        settings.kneeDb = bounded(s.kneeDb, 0.0, 24.0, 6.0);
        settings.attackMs = bounded(s.attackMs, 0.01, 1000.0, 10.0);
        settings.releaseMs = bounded(s.releaseMs, 1.0, 5000.0, 100.0);
        slope = 1.0 / settings.ratio - 1.0;
        attack = coefficient(sampleRate, settings.attackMs);
        release = coefficient(sampleRate, settings.releaseMs);
    }

    void reset() noexcept { reduction = 0.0; }

    static double detectorDb(double sample) noexcept
    {
        if (!std::isfinite(sample)) return -240.0;
        return 20.0 * std::log10(std::clamp(std::abs(sample), 1.0e-12, 1.0e6));
    }

    double targetGainDb(double levelDb) const noexcept
    {
        const double x = bounded(levelDb, -240.0, 120.0, -240.0) - settings.thresholdDb;
        const double w = settings.kneeDb;
        if (w == 0.0 || x >= 0.5 * w) return slope * std::max(0.0, x);
        if (x <= -0.5 * w) return 0.0;
        const double z = x + 0.5 * w;
        return slope * z * z / (2.0 * w);
    }

    // Returns a linear gain in [0,1]; no audio output or makeup gain here.
    double processDetector(double sample) noexcept
    {
        const double target = targetGainDb(detectorDb(sample));
        const double a = target < reduction ? attack : release;
        reduction = std::min(0.0, reduction + a * (target - reduction));
        if (std::abs(reduction) < 1.0e-12) reduction = 0.0;
        return std::pow(10.0, reduction / 20.0);
    }

    double gainDb() const noexcept { return reduction; }

private:
    static double bounded(double x, double lo, double hi, double fallback) noexcept
    {
        return std::isfinite(x) ? std::clamp(x, lo, hi) : fallback;
    }
    static double coefficient(double fs, double ms) noexcept
    {
        return -std::expm1(-1000.0 / (fs * ms));
    }
    CompressorSettings settings{};
    double slope = 0.0, attack = 1.0, release = 1.0, reduction = 0.0;
};
} // namespace synthcat::dynamics
