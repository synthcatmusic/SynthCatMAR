#pragma once
#include "ThreeBandCrossoverDynamicFIRStaggered.h"
#include "ThreeBandDetectorSources.h"
#include "../Sidechain/SidechainHistory.h"
#include <memory>
#include <utility>

namespace synthcat::dynamics {
// Fixed-cutoff candidate, matching current ThreeBandModule linear-phase policy.
// Keys are aligned to the module INPUT, not to the already delayed output.
// No dynamic bank submissions: synchronized concurrent publication needs a
// shared transaction across the three engines, not independent submit calls.
class ThreeBandFIRDetectorBank final {
public:
    using Selector=ThreeBandDetectorSources;
    using Bands=Selector::Bands;
    using Sample=dsp::SidechainHistory::Sample;
    using Filter=ThreeBandCrossoverDynamicFIRStaggered;
    struct Frame { Bands programme{}, detector{}; bool preReady=false, externalReady=false; };
    bool prepare(double fs,int nc,double low=180.,double high=2500.,std::size_t partition=256,Selector::Sources initial={}) {
        if(nc!=1&&nc!=2)return false;
        ThreeBandFIRDetectorBank next;
        for(auto& c:next.filters){c=std::make_unique<Filter>();if(!c->prepare(fs,low,high,partition))return false;}
        next.channels=nc;next.selector.prepare(fs,initial);next.sources=initial;
        const auto half=next.latencySamples()-partition;
        next.support=2*half+partition+1;
        *this=std::move(next);return true;
    }
    void setSources(Selector::Sources s) noexcept {sources=s;selector.setTargets(s);}
    void reset() noexcept {if(!channels)return;for(auto& c:filters)c->reset();runs={};widths={};selector.reset(sources);}
    std::size_t latencySamples() const noexcept {return filters[0]?filters[0]->latencySamples():0;}
    std::size_t warmupSamples() const noexcept {return support;}
    Frame process(float l,float r,Sample pre,Sample external) noexcept {
        if(!channels)return {};
        auto programme=split(filters[0]->process(l,channels==1?l:r));
        if(channels==1)for(auto& b:programme)b[1]=b[0];
        const auto p=key(0,pre),e=key(1,external);
        return {programme,selector.next(programme,p,e),p.available,e.available};
    }
private:
    static Bands split(Filter::Frame s) noexcept {return {{{s.left.low,s.right.low},{s.left.mid,s.right.mid},{s.left.high,s.right.high}}};}
    Selector::Key key(std::size_t i,Sample s) noexcept {
        const bool valid=s.channels==1||s.channels==2;
        // Missing key or width change invalidates the entire convolution window.
        // Advance on silence, never reset an FFT engine inside a sample callback.
        if(!valid){runs[i]=0;widths[i]=0;}
        else {if(widths[i]!=s.channels)runs[i]=0;widths[i]=s.channels;if(runs[i]<support)++runs[i];}
        auto b=split(filters[i+1]->process(valid?s.left:0.f,valid?(s.channels==1?s.left:s.right):0.f));
        if(channels==1)for(auto& v:b)v[0]=v[1]=std::max(std::abs(v[0]),std::abs(v[1]));
        return {b,valid&&runs[i]>=support};
    }
    std::array<std::unique_ptr<Filter>,3> filters{};
    Selector selector;
    Selector::Sources sources{};
    std::array<std::size_t,2> runs{};
    std::array<unsigned,2> widths{};
    std::size_t support=0;
    int channels=0;
};
}
