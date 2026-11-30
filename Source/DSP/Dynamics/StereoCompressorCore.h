#pragma once
#include "CompressorCore.h"
#include <array>

namespace synthcat::dynamics {
enum class DetectorMode { Peak, RMS };
struct StereoGain { double left, right; };

// Own on one thread. All six envelopes remain warm; no allocation or lookahead.
class StereoCompressorCore {
public:
    StereoCompressorCore() noexcept { configure(48000.0, {}, 30.0); }
    void configure(double fs, CompressorSettings settings, double rmsMs) noexcept {
        fs = std::isfinite(fs) ? std::clamp(fs, 8000.0, 384000.0) : 48000.0;
        rmsMs = std::isfinite(rmsMs) ? std::clamp(rmsMs, 1.0, 500.0) : 30.0;
        rmsAlpha = -std::expm1(-1000.0 / (fs * rmsMs));
        for (auto& lane : lanes) lane.configure(fs, settings);
    }
    void reset() noexcept {
        power = {};
        for (auto& lane : lanes) lane.reset();
    }
    StereoGain process(double left, double right, DetectorMode mode, double link) noexcept {
        const double l = magnitude(left), r = magnitude(right);
        const double rl = updateRms(0, l), rr = updateRms(1, r);
        tick(0, l, r);
        tick(3, rl, rr);
        const int offset = mode == DetectorMode::RMS ? 3 : 0;
        link = std::isfinite(link) ? std::clamp(link, 0.0, 1.0) : 1.0;
        const double common = lanes[offset+2].gainDb();
        return {blend(lanes[offset].gainDb(), common, link),
                blend(lanes[offset+1].gainDb(), common, link)};
    }
    double rmsMagnitude(unsigned channel) const noexcept {
        return channel < power.size() ? std::sqrt(power[channel]) : 0.0;
    }
private:
    static double magnitude(double x) noexcept {
        return std::isfinite(x) ? std::min(std::abs(x), 1.0e6) : 0.0;
    }
    double updateRms(unsigned i, double x) noexcept {
        power[i] = std::max(0.0, power[i] + rmsAlpha * (x*x - power[i]));
        if (power[i] < 1e-24) power[i] = 0.0;
        return std::sqrt(power[i]);
    }
    void tick(int i, double l, double r) noexcept {
        lanes[i].processDetector(l);
        lanes[i+1].processDetector(r);
        lanes[i+2].processDetector(std::max(l,r));
    }
    static double blend(double a, double b, double link) noexcept {
        if (link == 1.0) return std::pow(10.0, b / 20.0);
        return std::pow(10.0, ((1.0-link)*a + link*b) / 20.0);
    }
    std::array<CompressorCore,6> lanes{};
    std::array<double,2> power{};
    double rmsAlpha = 1.0;
};
} // namespace synthcat::dynamics
