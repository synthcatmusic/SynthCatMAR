#pragma once
#include "ThreeBandCrossoverMinimumPhase.h"
#include "ThreeBandDetectorSources.h"
#include "../Sidechain/SidechainHistory.h"

namespace synthcat::dynamics {
// Single audio owner. All three crossovers advance on the same sample clock.
// Keys must be aligned to the module input (active-chain prefix latency only).
// Missing input advances the filter with zeros, but selects local fallback.
// Reconnection may expose the remaining IIR tail; no connection ramp here.
class ThreeBandIIRDetectorBank final {
public:
    using Selector=ThreeBandDetectorSources;
    using Bands=Selector::Bands;
    using Sample=dsp::SidechainHistory::Sample;
    struct Frame { Bands programme{}, detector{}; };
    bool prepare(double fs,int nc,double low=180.,double high=2500.,Selector::Sources initial={}) noexcept {
        if(nc!=1&&nc!=2)return false;
        ThreeBandIIRDetectorBank next;
        for(auto& c:next.filters)if(!c.prepare(fs,low,high))return false;
        next.channels=nc;next.selector.prepare(fs,initial);next.sources=initial;
        *this=next;return true;
    }
    bool setTargets(double low,double high) noexcept {
        if(!channels)return false;
        // Same initial state and validation rules; no partial valid update.
        if(!filters[0].setTargets(low,high))return false;
        (void)filters[1].setTargets(low,high);(void)filters[2].setTargets(low,high);return true;
    }
    void setSources(Selector::Sources s) noexcept { sources=s;selector.setTargets(s); }
    void reset() noexcept {for(auto& c:filters)c.reset();selector.reset(sources);}
    static constexpr unsigned latencySamples() noexcept {return 0;}
    Frame process(float l,float r,Sample pre,Sample external) noexcept {
        if(!channels)return {};
        auto programme=split(filters[0].process(l,channels==1?l:r));
        if(channels==1)for(auto& b:programme)b[1]=b[0];
        const auto p=key(filters[1],pre),e=key(filters[2],external);
        return {programme,selector.next(programme,p,e)};
    }
private:
    static Bands split(ThreeBandCrossoverMinimumPhase::Stereo s) noexcept {
        return {{{s.left.low,s.right.low},{s.left.mid,s.right.mid},{s.left.high,s.right.high}}};
    }
    Selector::Key key(ThreeBandCrossoverMinimumPhase& c,Sample s) noexcept {
        const bool valid=s.channels==1||s.channels==2;
        auto b=split(c.process(valid?s.left:0.f,valid?(s.channels==1?s.left:s.right):0.f));
        // Stereo-to-mono max magnitude only AFTER filtering each signed channel.
        if(channels==1)for(auto& v:b)v[0]=v[1]=std::max(std::abs(v[0]),std::abs(v[1]));
        return {b,valid};
    }
    std::array<ThreeBandCrossoverMinimumPhase,3> filters{};
    Selector selector;
    Selector::Sources sources{};
    int channels=0;
};
}
