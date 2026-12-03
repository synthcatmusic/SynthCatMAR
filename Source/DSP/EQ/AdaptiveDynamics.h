#pragma once
#include "DynamicDetector.h"
namespace synthcat::eq {
// 8.5b: opt-in, single-owner adaptive threshold and time coefficients.
// A slow, gated baseline in dB tracks the selected detector, not programme audio.
struct AdaptiveSettings {
    bool autoThreshold=false, autoTiming=false;
    double offsetDb=6., baselineMs=2000., gateDb=-90.;
};
inline bool validAdaptiveSettings(const AdaptiveSettings& a) noexcept {
    return std::isfinite(a.offsetDb)&&a.offsetDb>=0.&&a.offsetDb<=24.
        &&std::isfinite(a.baselineMs)&&a.baselineMs>=250.&&a.baselineMs<=10000.
        &&std::isfinite(a.gateDb)&&a.gateDb>=-120.&&a.gateDb<=-40.;
}
struct AdaptiveReading {double thresholdDb=-24.,baselineDb=-240.;bool learned=false;};
class AdaptiveDynamics {
public:
    bool prepare(double fs,const DynamicSettings& d,const AdaptiveSettings& a) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||!validDynamicSettings(d)||!validAdaptiveSettings(a))return false;
        cfg=d;options=a;
        baselineRate=-std::expm1(-1000.*d.controlFrames/(fs*a.baselineMs));
        attack=coefficient(fs,d.attackMs);release=coefficient(fs,d.releaseMs);
        fastAttack=coefficient(fs,std::max(.01,d.attackMs*.5));
        slowRelease=coefficient(fs,std::min(5000.,d.releaseMs*3.));
        acquireFrames=static_cast<unsigned>(std::ceil(fs*.100/d.controlFrames));
        reset();return true;
    }
    // A prepared control snapshot carries coefficients only. Preserve the learner
    // and gain trajectory (owned by the detector); changing the learning policy
    // intentionally reacquires the baseline. Called on the audio owner.
    void adoptPreparedControls(const AdaptiveDynamics& p) noexcept {
        const bool relearn=options.autoThreshold!=p.options.autoThreshold
            ||options.gateDb!=p.options.gateDb;
        cfg=p.cfg;options=p.options;baselineRate=p.baselineRate;attack=p.attack;
        release=p.release;fastAttack=p.fastAttack;slowRelease=p.slowRelease;
        acquireFrames=p.acquireFrames;
        if(relearn)reset();
        if(!options.autoThreshold)state.thresholdDb=cfg.thresholdDb;
    }
    void reset() noexcept {state={cfg.thresholdDb,-240.,false};acquired=0;}
    // Explicit source retarget: discard learner, release existing gain normally;
    // reacquire 100 ms of above-gate observations after the crossfade.
    void forget() noexcept {if(options.autoThreshold){state.learned=false;acquired=0;}}
    double target(double level,bool transitioning=false) noexcept {
        if(!options.autoThreshold)return dynamicTargetDb(level,cfg);
        if(transitioning)return 0.;
        if(!std::isfinite(level)||level<options.gateDb){
            if(!state.learned)acquired=0;
            return 0.;
        }
        // Bound the learner only, not the actual gain-computer input.
        const double observation=std::clamp(level,-120.,24.);
        if(!state.learned){
            ++acquired;
            if(acquired==1)state.baselineDb=observation;
            else state.baselineDb+=(observation-state.baselineDb)/acquired;
            state.thresholdDb=std::clamp(state.baselineDb+options.offsetDb,-100.,0.);
            state.learned=acquired>=acquireFrames;
            return 0.;
        }
        state.thresholdDb=std::clamp(state.baselineDb+options.offsetDb,-100.,0.);
        auto d=cfg;d.thresholdDb=state.thresholdDb;
        const double t=dynamicTargetDb(level,d);
        state.baselineDb+=baselineRate*(observation-state.baselineDb);
        return t;
    }
    double smoothingRate(double targetDb,double gainDb) const noexcept {
        const bool rising=std::abs(targetDb)>std::abs(gainDb);
        if(!options.autoTiming)return rising?attack:release;
        // Heuristic: deeper moves engage a faster attack and slower release.
        // Coefficient interpolation is bounded by the prepared endpoints.
        const double depth=std::clamp(std::abs(rising?targetDb:gainDb)/12.,0.,1.);
        return rising?attack+depth*(fastAttack-attack):release+depth*(slowRelease-release);
    }
    AdaptiveReading reading() const noexcept {return state;}
private:
    static double coefficient(double fs,double ms) noexcept{return -std::expm1(-1000./(fs*ms));}
    DynamicSettings cfg{};AdaptiveSettings options{};AdaptiveReading state{};
    unsigned acquireFrames=1,acquired=0;
    double baselineRate=0.,attack=0.,release=0.,fastAttack=0.,slowRelease=0.;
};
}
