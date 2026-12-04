#pragma once
#include "../../DSP/Dynamics/CompressorCore.h"

namespace synthcat::gui {
// Static, requested-control transfer for equal steady programme/key levels.
// Not a live output prediction: detector routing, envelopes, stereo link,
// smoothing, bypass and transport are deliberately outside this model.
class CompressorTransferModel {
public:
    struct Point { double wetDb, mixedDb; };

    void configure(dynamics::CompressorSettings settings, double makeupDb, double mix) noexcept {
        curve.configure(48000.,settings);
        makeup=std::isfinite(makeupDb)?std::clamp(makeupDb,-24.,24.):0.;
        wetMix=std::isfinite(mix)?std::clamp(mix,0.,1.):1.;
        makeupGain=std::pow(10.,makeup/20.);
    }

    Point at(double inputDb) const noexcept {
        inputDb=std::isfinite(inputDb)?std::clamp(inputDb,-240.,120.):-240.;
        const double gr=curve.targetGainDb(inputDb);
        const double wet=inputDb+gr;
        if(wetMix==0.)return {wet,inputDb};
        if(wetMix==1.)return {wet,wet+makeup};
        const double gain=(1.-wetMix)+wetMix*std::pow(10.,gr/20.)*makeupGain;
        return {wet,inputDb+20.*std::log10(gain)};
    }
private:
    dynamics::CompressorCore curve;
    double makeup=0.,wetMix=1.,makeupGain=1.;
};
}
