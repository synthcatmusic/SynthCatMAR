#pragma once
#include "ThreeBandIIRDetectorBank.h"
#include "ThreeBandFIRDetectorBank.h"
#include <vector>

namespace synthcat::dynamics {
// Single audio owner. No dynamic FIR bank submission. Both banks stay warm.
// Keys are aligned to the module INPUT by the caller, not its output.
// Apply independent dynamics to each Frame, then mix rendered audio using weight.
// Never mix detector waveforms or gains across phase modes.
class ThreeBandDualPhaseDetectorBank final {
public:
    using Selector=ThreeBandDetectorSources;
    using Sample=dsp::SidechainHistory::Sample;
    enum class Mode { minimumPhase,linearPhase };
    struct Frame { ThreeBandIIRDetectorBank::Frame iir{}; ThreeBandFIRDetectorBank::Frame fir{}; double linearWeight=0.; };
    bool prepare(double fs,int nc,Mode initial,double low=180.,double high=2500.,std::size_t p=256,
                 Selector::Sources sources={},double switchMs=5.) {
        if(!valid(initial)||!std::isfinite(switchMs)||switchMs<1.||switchMs>100.)return false;
        ThreeBandDualPhaseDetectorBank next;
        if(!next.iir.prepare(fs,nc,low,high,sources)||!next.fir.prepare(fs,nc,180.,2500.,p,sources))return false;
        next.delay.resize(next.fir.latencySamples()+1);
        next.duration=static_cast<unsigned>(std::llround(fs*switchMs*.001));
        next.target=initial;next.channels=nc;next.reset();*this=std::move(next);return true;
    }
    std::size_t latencySamples()const noexcept{return fir.latencySamples();}
    bool setIIRCutoffs(double l,double h)noexcept{return iir.setTargets(l,h);}
    void setSources(Selector::Sources s)noexcept{iir.setSources(s);fir.setSources(s);}
    void request(Mode mode)noexcept{if(channels&&valid(mode)&&mode!=target){target=mode;remaining=duration;step=(targetWeight()-weight)/duration;}}
    bool transitioning()const noexcept{return remaining!=0;}
    void reset()noexcept{if(!channels)return;iir.reset();fir.reset();std::fill(delay.begin(),delay.end(),Input{});pos=0;weight=targetWeight();remaining=0;step=0.;}
    Frame process(float l,float r,Sample pre,Sample external)noexcept{
        if(!channels)return {};
        l=std::isfinite(l)?l:0.f;r=channels==1?l:std::isfinite(r)?r:0.f;
        delay[pos]={l,r,pre,external};if(++pos==delay.size())pos=0;const auto d=delay[pos];
        auto a=iir.process(d.l,d.r,d.pre,d.external);
        auto b=fir.process(l,r,pre,external);
        if(remaining&&--remaining==0)weight=targetWeight();else if(remaining)weight=std::clamp(weight+step,0.,1.);
        return {a,b,weight};
    }
private:
    struct Input {float l=0.f,r=0.f;Sample pre{},external{};};
    static bool valid(Mode m)noexcept{return m==Mode::minimumPhase||m==Mode::linearPhase;}
    double targetWeight()const noexcept{return target==Mode::linearPhase?1.:0.;}
    ThreeBandIIRDetectorBank iir;ThreeBandFIRDetectorBank fir;
    std::vector<Input> delay;std::size_t pos=0;int channels=0;
    Mode target=Mode::minimumPhase;unsigned duration=1,remaining=0;double weight=0.,step=0.;
};
}
