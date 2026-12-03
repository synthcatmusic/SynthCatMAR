#pragma once
#include "../Chain/ProcessingModule.h"
#include "LiveFixedLatencyEQBridge.h"
namespace synthcat::dsp {
// Native opt-in probe. One control producer; stopped prepare and destruction.
// Not registered by factory/APVTS. Chain owns aligned dry, bypass and PDC.
class LiveFixedLatencyEQModule final:public ProcessingModule {
public:
    using Submit=eq::LiveFixedLatencyEQBridge::Submit;
    LiveFixedLatencyEQModule(eq::FixedEQConfiguration initial,unsigned budget):configuration(std::move(initial)),reserved(budget){}
    void prepare(double sr,int,int ch) override {ready=ch>0&&bridge.prepare(sr,static_cast<unsigned>(ch),reserved,configuration);}
    void reset() noexcept override {if(ready)bridge.reset();}
    int getLatencySamples() const noexcept override{return ready?static_cast<int>(bridge.latencySamples()):0;}
    bool usesSidechain() const noexcept override{return true;}
    bool isReady() const noexcept{return ready;}
    Submit submit(const eq::FixedEQConfiguration& cfg) noexcept{return ready?bridge.submit(cfg):Submit::invalid;}
    std::uint64_t appliedRevision() const noexcept{return ready?bridge.appliedRevision():0;}
    void process(float* const* ch,int count,int n) noexcept override{if(ready)bridge.process(ch,count,n);}
    void processWithSidechain(float* const* ch,int count,int n,const SidechainContext& context) noexcept override{
        if(ready)bridge.processFloat(ch,count,n,[&](int i,unsigned extra) noexcept{using H=SidechainHistory;const auto p=context.readWithAdditionalLatency(H::Source::pre,i,extra),e=context.readWithAdditionalLatency(H::Source::external,i,extra);return eq::KeyPair{{p.left,p.right,p.channels},{e.left,e.right,e.channels}};});
    }
private:
    const eq::FixedEQConfiguration configuration;const unsigned reserved;
    eq::LiveFixedLatencyEQBridge bridge;bool ready=false;
};
}
