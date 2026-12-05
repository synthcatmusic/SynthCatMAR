#pragma once
#include "CompressorCore.h"
#include "CompressorDetectorTelemetry.h"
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
        setCurve(CompressorCore::prepareCurve(fs, settings));
    }
    void setCurve(CompressorCore::Curve c) noexcept {
        for (auto& lane : lanes) lane.setCurve(c);
    }
    void reset() noexcept {
        power = {}; detectorLevels={};
        for (auto& lane : lanes) lane.reset();
    }
    StereoGain process(double left, double right, DetectorMode mode, double link) noexcept {
        return processBlend(left, right, mode == DetectorMode::RMS ? 1.0 : 0.0, link);
    }
    StereoGain processBlend(double left, double right, double rmsMix, double link) noexcept {
        const double l = magnitude(left), r = magnitude(right);
        const double rl = updateRms(0, l), rr = updateRms(1, r);
        tick(0, l, r);
        tick(3, rl, rr);
        link = std::isfinite(link) ? std::clamp(link, 0.0, 1.0) : 1.0;
        rmsMix = std::isfinite(rmsMix) ? std::clamp(rmsMix, 0.0, 1.0) : 0.0;
        const double leftGain = channelGain(0, link, rmsMix);
        if (link == 1.0) return {leftGain, leftGain};
        return {leftGain, channelGain(1, link, rmsMix)};
    }
    void beginDetectorSegment() noexcept {detectorLevels={};}
    CompressorDetectorLevels lastDetectorLevels() const noexcept {return detectorLevels;}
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
        const double ld = CompressorCore::detectorDb(l), rd = CompressorCore::detectorDb(r);
        lanes[i].advanceLevelDb(ld);
        lanes[i+1].advanceLevelDb(rd);
        const auto maximum=std::max(ld,rd);
        lanes[i+2].advanceLevelDb(maximum);
        // detectorDb already bounds and sanitises; no new per-sample logarithms.
        auto& observed=i==0?detectorLevels.peakDb:detectorLevels.rmsDb;
        observed=std::max(observed,maximum);
    }
    double linkedDb(int i, int offset, double link) const noexcept {
        const double common = lanes[offset+2].gainDb();
        if (link == 1.0) return common;
        return (1.0-link)*lanes[offset+i].gainDb() + link*common;
    }
    double channelGain(int i, double link, double rmsMix) const noexcept {
        const double db = rmsMix == 0.0 ? linkedDb(i, 0, link)
            : rmsMix == 1.0 ? linkedDb(i, 3, link)
            : (1.0-rmsMix)*linkedDb(i, 0, link) + rmsMix*linkedDb(i, 3, link);
        return std::pow(10.0, db / 20.0);
    }
    CompressorDetectorLevels detectorLevels;
    std::array<CompressorCore,6> lanes{};
    std::array<double,2> power{};
    double rmsAlpha = 1.0;
};
} // namespace synthcat::dynamics
