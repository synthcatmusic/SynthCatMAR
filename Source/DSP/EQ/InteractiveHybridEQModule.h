#pragma once
#include "../Chain/ProcessingModule.h"
#include "InteractiveHybridEQBridge.h"
namespace synthcat::dsp {
// Dedicated native probe; no factory/APVTS registration in 8.9d.3.
class InteractiveHybridEQModule final:public ProcessingModule {
public:
    using Submit=eq::InteractiveHybridEQBridge::Submit;
    InteractiveHybridEQModule(eq::FixedEQConfiguration initial,unsigned budget):configuration(std::move(initial)),reserved(budget){}
    void prepare(double sr,int,int ch) override{ready=ch>0&&bridge.prepare(sr,static_cast<unsigned>(ch),reserved,configuration);}
    void reset() noexcept override{if(ready)bridge.reset();}
    int getLatencySamples() const noexcept override{return ready?static_cast<int>(bridge.latencySamples()):0;}
    bool usesSidechain() const noexcept override{return true;}
    bool isReady() const noexcept{return ready;}
    Submit submit(const eq::FixedEQConfiguration& c) noexcept{return ready?bridge.submit(c):Submit::invalid;}
    std::uint64_t adoptedRevision() const noexcept{return ready?bridge.adoptedRevision():0;}
    void process(float* const* p,int ch,int n) noexcept override{if(ready)bridge.process(p,ch,n);}
    void processWithSidechain(float* const* p,int ch,int n,const SidechainContext& context) noexcept override{
        if(ready)bridge.processFloat(p,ch,n,[&](int i,unsigned) noexcept{using H=SidechainHistory;const auto pre=context.read(H::Source::pre,i),ext=context.read(H::Source::external,i);return eq::KeyPair{{pre.left,pre.right,pre.channels},{ext.left,ext.right,ext.channels}};});
    }
private:
    const eq::FixedEQConfiguration configuration;const unsigned reserved;
    eq::InteractiveHybridEQBridge bridge;bool ready=false;
};
}
