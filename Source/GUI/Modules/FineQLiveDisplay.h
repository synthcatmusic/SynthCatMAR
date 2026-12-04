#pragma once
#include "../../DSP/EQ/EQDisplayTelemetry.h"
namespace synthcat::gui::fineq {
// A structural-bank freshness gate, not proof that every incremental
// parameter update has reached the spectral frame. Reject old/transitioning
// banks and invalid geometry before presenting measurements as live.
inline bool liveDisplayCurrent(const eq::EQDisplaySnapshot& s,double rate,unsigned channels,
                               bool live,bool bypassed,bool recent,int status,
                               std::uint64_t requested,std::uint64_t applied) noexcept {
    return live&&!bypassed&&recent&&status==1&&s.sampleClock!=0&&s.bankRevision!=0&&
        s.targetRevision==0&&s.bankRevision==requested&&s.bankRevision==applied&&
        std::isfinite(rate)&&rate>=8000.&&rate<=384000.&&s.sampleRate==rate&&
        (channels==1||channels==2)&&s.channels==channels;
}
inline bool spectralDisplayAvailable(const eq::EQDisplaySnapshot& s) noexcept {
    return s.spectral.frames>0&&s.spectral.bins>1&&s.spectral.bins<=eq::SpectralTelemetrySnapshot::maxBins&&
        (s.channels==1||s.channels==2)&&s.spectral.channels==s.channels;
}
}
