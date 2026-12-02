#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace synthcat::dynamics {
// Single non-audio producer. No claim of audio-thread safety for engine.submit().
// lastAccepted is the last enqueued endpoint, NOT necessarily the audible cutoff.
class ThreeBandCutoffTrajectory {
public:
    struct Cutoffs { double low=180.,high=2500.; };
    static constexpr double maxStepHz=10.;
    bool reset(Cutoffs knownEndpoint) noexcept {
        if(!valid(knownEndpoint))return false;
        accepted=target=knownEndpoint;return true;
    }
    bool setTarget(Cutoffs value) noexcept {
        if(!valid(value))return false;
        target=value;return true;
    }
    Cutoffs lastAccepted() const noexcept {return accepted;}
    Cutoffs requested() const noexcept {return target;}
    bool pending() const noexcept {return accepted.low!=target.low||accepted.high!=target.high;}
    // One submission attempt per call. Failed/busy submission does not advance.
    // A changed target replaces the remaining path, not already queued banks.
    template<class Engine> bool pump(Engine& engine) {
        if(!pending())return false;
        const auto move=[](double from,double to){const double delta=to-from;return std::abs(delta)<=maxStepHz?to:from+std::clamp(delta,-maxStepHz,maxStepHz);};
        Cutoffs next{move(accepted.low,target.low),move(accepted.high,target.high)};
        if(!engine.submit(next.low,next.high))return false;
        accepted=next;return true;
    }
private:
    static bool valid(Cutoffs v) noexcept {return std::isfinite(v.low)&&std::isfinite(v.high)&&v.low>=150.&&v.low<=800.&&v.high>=1500.&&v.high<=8000.;}
    Cutoffs accepted{},target{};
};
}
