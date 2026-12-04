#pragma once
#include "../../DSP/EQ/AutomaticEQHostControls.h"
namespace synthcat::gui::fineq {
// Requested steady-state attenuation ceiling, not the current cut. Temporal
// release can leave the live cut above this ceiling after depth/mask edits.
// One primary selected node, exact FFT bin grid of the compiled request.
struct SpectralRangePreview {
    unsigned slot=eq::slotCount,bins=0;
    bool valid=false,hasCut=false;
    double rate=0.,depth=0.;
    std::array<float,eq::SpectralTelemetrySnapshot::maxBins> cuts{};
};
inline SpectralRangePreview buildSpectralRange(const eq::FixedEQConfiguration& c,double fs,unsigned slot) noexcept {
    SpectralRangePreview out;
    if(slot>=eq::slotCount||!c.spectralEnabled||!std::isfinite(fs)||fs<8000.||fs>384000.||
       (c.fft!=1024&&c.fft!=2048&&c.fft!=4096&&c.fft!=8192))return out;
    const auto lane=c.spectralNodeLane[slot];if(lane>=eq::slotCount)return out;
    const auto& b=c.spectral[lane];const auto& d=b.dynamics;
    if(!b.enabled||!b.envelope.valid()||b.envelope.shape==eq::SpectralEnvelopeShape::region||
       !std::isfinite(d.maxCutDb)||d.maxCutDb<0.||d.maxCutDb>30.||!std::isfinite(d.ratio)||d.ratio<1.||d.ratio>40.)return out;
    out.slot=slot;out.bins=c.fft/2+1;out.rate=fs;out.depth=d.maxCutDb;out.valid=true;
    if(d.ratio==1.||d.maxCutDb==0.)return out;
    for(unsigned k=0;k<out.bins;++k){out.cuts[k]=static_cast<float>(d.maxCutDb*b.envelope.weight(double(k)*fs/c.fft));out.hasCut|=out.cuts[k]>0.f;}
    return out;
}
// Message-thread cache. Full host decoding is done only when the request key
// changes. Never read a live engine or publish new DSP parameters here.
class SpectralRangeCache {
public:
    const SpectralRangePreview& get() const noexcept {return result;}
    bool update(const eq::AutomaticHostControls& raw,double fs,unsigned channels,unsigned slot) noexcept {
        if(have&&raw==last&&fs==rate&&channels==width&&slot==selected)return false;
        have=true;last=raw;rate=fs;width=channels;selected=slot;
        eq::FixedEQConfiguration c;
        result=slot<eq::slotCount&&eq::decodeUnifiedHostControls(raw.fixed,fs,channels,c)?buildSpectralRange(c,fs,slot):SpectralRangePreview{};
        return true;
    }
private:
    eq::AutomaticHostControls last{};
    SpectralRangePreview result{};
    double rate=0.;unsigned width=0,selected=eq::slotCount;bool have=false;
};
}
