#pragma once

#include <algorithm>
#include <cmath>
#include "CompressorAdaptiveRelease.h"
#include "CompressorStyle.h"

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
    double autoRelease = 0.0;
    CompressorStyle style = CompressorStyle::Digital;
};

class CompressorCore
{
public:
    CompressorCore() noexcept { configure(48000.0, {}); }

    struct Curve {
        double threshold, slope, knee, attack, release;
        CompressorAdaptiveRelease::Coefficients adaptive{};
        double autoMix=0.;
        CompressorStyleWeights style{1.,0.,0.,0.,0.};
    };

    static Curve prepareCurve(double sampleRate, CompressorSettings s) noexcept
    {
        sampleRate = bounded(sampleRate, 8000.0, 384000.0, 48000.0);
        return {bounded(s.thresholdDb, -80.0, 0.0, -18.0),
                1.0 / bounded(s.ratio, 1.0, 40.0, 2.0) - 1.0,
                bounded(s.kneeDb, 0.0, 24.0, 6.0),
                coefficient(sampleRate, bounded(s.attackMs, 0.01, 1000.0, 10.0)),
                coefficient(sampleRate, bounded(s.releaseMs, 1.0, 5000.0, 100.0)),
                CompressorAdaptiveRelease::prepare(sampleRate,s.releaseMs),
                bounded(s.autoRelease,0.,1.,0.),styleWeights(s.style)};
    }

    // Only on the owning thread. Curve must be prepared or interpolated between
    // prepared curves (all fields finite and within the factory bounds).
    void setCurve(Curve c) noexcept { curve = c; }
    void configure(double sampleRate, CompressorSettings s) noexcept
    {
        setCurve(prepareCurve(sampleRate, s));
    }

    void reset() noexcept { reduction = 0.0; adaptiveRelease.reset(); }

    static double detectorDb(double sample) noexcept
    {
        if (!std::isfinite(sample)) return -240.0;
        return 20.0 * std::log10(std::clamp(std::abs(sample), 1.0e-12, 1.0e6));
    }

    double targetGainDb(double levelDb) const noexcept
    { return styledTarget(baseTargetGainDb(levelDb),curve.style); }

private:
    double baseTargetGainDb(double levelDb) const noexcept
    {
        const double x = bounded(levelDb, -240.0, 120.0, -240.0) - curve.threshold;
        const double w = curve.knee;
        if (w == 0.0 || x >= 0.5 * w) return curve.slope * std::max(0.0, x);
        if (x <= -0.5 * w) return 0.0;
        const double z = x + 0.5 * w;
        return curve.slope * z * z / (2.0 * w);
    }

public:
    // Returns a linear gain in [0,1]; no audio output or makeup gain here.
    double processDetector(double sample) noexcept
    {
        advanceLevelDb(detectorDb(sample));
        return std::pow(10.0, reduction / 20.0);
    }

    void advanceLevelDb(double levelDb) noexcept
    {
        const double target = targetGainDb(levelDb);
        const double release=adaptiveRelease.tick(target,curve.release,curve.adaptive,curve.autoMix);
        const bool attacking=target<reduction;
        const double a=styledCoefficient(attacking?curve.attack:release,attacking,target,adaptiveRelease.programmeMemory(),curve.style);
        reduction = std::min(0.0, reduction + a * (target - reduction));
        if (std::abs(reduction) < 1.0e-12) reduction = 0.0;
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
    Curve curve{};
    CompressorAdaptiveRelease adaptiveRelease;
    double reduction = 0.0;
};
} // namespace synthcat::dynamics
