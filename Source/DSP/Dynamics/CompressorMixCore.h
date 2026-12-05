#pragma once
#include "StereoCompressorCore.h"
#include <limits>

namespace synthcat::dynamics {
struct CompressorMixSettings {
    double makeupDb = 0.0, mix = 1.0, link = 1.0;
    DetectorMode mode = DetectorMode::Peak;
};
struct CompressorFrame { float left, right; StereoGain wetGain; };

// Single-owner, zero-lookahead candidate; prepare only while processing is stopped.
class CompressorMixCore {
public:
    void prepare(double fs, CompressorSettings settings, double rmsMs,
                 CompressorMixSettings initial = {}) noexcept {
        fs = bounded(fs, 8000.0, 384000.0, 48000.0);
        sampleRate = fs;
        rampSamples = static_cast<unsigned>(std::round(fs*0.020));
        stereo.configure(fs, settings, rmsMs);
        setDynamicsTargets(settings);
        setTargets(initial);
        reset();
    }
    void setTargets(CompressorMixSettings s) noexcept {
        makeup.set(bounded(s.makeupDb, -24.0, 24.0, 0.0), rampSamples);
        mix.set(bounded(s.mix, 0.0, 1.0, 1.0), rampSamples);
        link.set(bounded(s.link, 0.0, 1.0, 1.0), rampSamples);
        mode.set(s.mode == DetectorMode::RMS ? 1.0 : 0.0, rampSamples);
    }
    // Called on the processing owner, at a control boundary; no host-thread writes.
    void setDynamicsTargets(CompressorSettings s) noexcept {
        const auto c = CompressorCore::prepareCurve(sampleRate,s);
        threshold.set(c.threshold,rampSamples); slope.set(c.slope,rampSamples);
        knee.set(c.knee,rampSamples); attack.set(c.attack,rampSamples);
        release.set(c.release,rampSamples);
        autoRelease.set(c.autoMix,rampSamples);
        releaseFast.set(c.adaptive.fast,rampSamples);releaseSlow.set(c.adaptive.slow,rampSamples);
        memoryCharge=c.adaptive.charge;memoryDischarge=c.adaptive.discharge;
        bool changed=false;
        for(std::size_t i=0;i<styles.size();++i)changed|=styles[i].target!=c.style[i];
        if(changed)for(std::size_t i=0;i<styles.size();++i){
            // Every component shares the same ramp horizon, even if its
            // destination is unchanged during a mid-transition retarget.
            auto& w=styles[i];w.target=c.style[i];w.remaining=rampSamples;
            w.step=(w.target-w.value)/static_cast<double>(rampSamples);
        }
    }
    void reset() noexcept {
        stereo.reset(); makeup.snap(); mix.snap(); link.snap(); mode.snap();
        threshold.snap(); slope.snap(); knee.snap(); attack.snap(); release.snap();
        autoRelease.snap();releaseFast.snap();releaseSlow.snap();
        for(auto& style:styles)style.snap();
        updateCurve();
        makeupGain = std::pow(10.0, makeup.value/20.0);
    }
    void beginDetectorSegment() noexcept {stereo.beginDetectorSegment();}
    CompressorDetectorLevels lastDetectorLevels() const noexcept {return stereo.lastDetectorLevels();}
    CompressorFrame process(float l, float r) noexcept {
        return process(l,r,finite(l),finite(r));
    }
    // Key and programme are independent. Only programme samples are rendered.
    CompressorFrame process(float l, float r, double keyL, double keyR) noexcept {
        l = finite(l); r = finite(r);
        const double m = mix.next();
        if (makeup.remaining) makeupGain = std::pow(10.0, makeup.next()/20.0);
        const double k = link.next(), d = mode.next();
        if (threshold.remaining || slope.remaining || knee.remaining || attack.remaining || release.remaining || autoRelease.remaining || releaseFast.remaining || releaseSlow.remaining || styleRamping()) updateCurve();
        const auto g = stereo.processBlend(keyL,keyR,d,k);
        return {render(l,g.left,makeupGain,m), render(r,g.right,makeupGain,m), g};
    }
private:
    struct Ramp {
        double value = 0.0, target = 0.0, step = 0.0;
        unsigned remaining = 0;
        void set(double x, unsigned n) noexcept {
            if (x == target) return;
            target = x; remaining = n; step = (target-value)/static_cast<double>(n);
        }
        void snap() noexcept { value = target; remaining = 0; step = 0.0; }
        double next() noexcept {
            if (remaining && --remaining == 0) snap();
            else if (remaining) value += step;
            return value;
        }
    };
    bool styleRamping() const noexcept {
        for(const auto& style:styles)if(style.remaining)return true;
        return false;
    }
    void updateCurve() noexcept {
        CompressorStyleWeights weights{};
        for(std::size_t i=0;i<styles.size();++i)weights[i]=std::clamp(styles[i].next(),0.,1.);
        stereo.setCurve({threshold.next(),slope.next(),knee.next(),attack.next(),release.next(),
            {releaseFast.next(),releaseSlow.next(),memoryCharge,memoryDischarge},autoRelease.next(),weights});
    }
    static double bounded(double x, double lo, double hi, double fallback) noexcept {
        return std::isfinite(x) ? std::clamp(x,lo,hi) : fallback;
    }
    static float finite(float x) noexcept { return std::isfinite(x) ? x : 0.0f; }
    static float render(float x, double gr, double makeupGain, double m) noexcept {
        if (m == 0.0) return x;
        const double y = static_cast<double>(x)*((1.0-m)+m*gr*makeupGain);
        const double limit = std::numeric_limits<float>::max();
        return static_cast<float>(std::clamp(y,-limit,limit));
    }
    StereoCompressorCore stereo;
    double sampleRate = 48000.0;
    double makeupGain = 1.0;
    unsigned rampSamples = 960;
    Ramp makeup, mix{1.0,1.0}, link{1.0,1.0}, mode;
    Ramp threshold, slope, knee, attack, release,autoRelease,releaseFast,releaseSlow;
    std::array<Ramp,5> styles{{Ramp{1.,1.},Ramp{},Ramp{},Ramp{},Ramp{}}};
    double memoryCharge=0.,memoryDischarge=0.;
};
} // namespace synthcat::dynamics
