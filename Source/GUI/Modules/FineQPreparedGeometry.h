#pragma once
#include <cmath>
namespace synthcat::gui::fineq {
// Geometry follows the prepared host, not the arrival of audio telemetry.
// A stopped or invalid stream retains the conventional offline preview.
struct PreparedGeometry {
    double rate=48000.;unsigned channels=2;bool prepared=false;
    bool matches(double sampleRate,unsigned width) const noexcept {
        return prepared&&rate==sampleRate&&channels==width;
    }
};
inline PreparedGeometry preparedGeometry(bool active,double rate,int channels) noexcept {
    if(!active||!std::isfinite(rate)||rate<8000.||rate>384000.||(channels!=1&&channels!=2))return {};
    return {rate,unsigned(channels),true};
}
}
