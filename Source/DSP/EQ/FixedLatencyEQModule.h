#pragma once
#include "../Chain/ProcessingModule.h"
#include "FixedLatencyEQBridge.h"

namespace synthcat::dsp {
// Opt-in native test adapter; NOT registered by the factory or APVTS.
// Config is fixed at construction, mode/resolution changes require a stopped
// reprepare (or replacement). ModuleChain supplies the aligned dry path.
class FixedLatencyEQModule final : public ProcessingModule {
public:
    explicit FixedLatencyEQModule(eq::FixedEQConfiguration c):configuration(std::move(c)){}
    void prepare(double sr,int,int channels) override {
        ready=channels>0&&bridge.prepare(sr,static_cast<unsigned>(channels),configuration);
    }
    void reset() noexcept override {if(ready)bridge.reset();}
    int getLatencySamples() const noexcept override {return ready?static_cast<int>(bridge.latencySamples()):0;}
    bool usesSidechain() const noexcept override {return true;}
    bool isReady() const noexcept{return ready;}
    void process(float* const* ch,int count,int n) noexcept override {
        if(ready)bridge.process(ch,count,n);
    }
    void processWithSidechain(float* const* ch,int count,int n,const SidechainContext& context) noexcept override {
        if(ready)bridge.processFloat(ch,count,n,[&](int i,unsigned extra) noexcept {
            using H=SidechainHistory;
            const auto p=context.readWithAdditionalLatency(H::Source::pre,i,extra);
            const auto e=context.readWithAdditionalLatency(H::Source::external,i,extra);
            return eq::KeyPair{{p.left,p.right,p.channels},{e.left,e.right,e.channels}};
        });
    }
private:
    const eq::FixedEQConfiguration configuration;
    eq::FixedLatencyEQBridge bridge;
    bool ready=false;
};
}
