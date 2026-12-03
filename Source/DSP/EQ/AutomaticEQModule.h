#pragma once
#include "../Chain/ProcessingModule.h"
#include "AutomaticEQBridge.h"
namespace synthcat::dsp {
// Native opt-in probe. One control producer; no APVTS registration yet.
class AutomaticEQModule final:public ProcessingModule {
public:
    using Submit=eq::AutomaticEQBridge::Submit;
    AutomaticEQModule(eq::FixedEQConfiguration initial,unsigned budget):configuration(std::move(initial)),reserved(budget){}
    void prepare(double sr,int,int ch) override{ready=ch>0&&bridge.prepare(sr,static_cast<unsigned>(ch),reserved,configuration);}
    void reset() noexcept override{if(ready)bridge.reset();}
    int getLatencySamples() const noexcept override{return ready?static_cast<int>(bridge.latencySamples()):0;}
    bool usesSidechain() const noexcept override{return true;}
    bool isReady() const noexcept{return ready;}
    Submit submit(const eq::FixedEQConfiguration& c) noexcept{return ready?bridge.submit(c):Submit::invalid;}
    eq::AutomaticEQBridge::BankStatus activeBank() const noexcept{return bridge.activeBank();}
    eq::AutomaticEQBridge::BankStatus requestedBank() const noexcept{return bridge.requestedBank();}
    void process(float* const* p,int ch,int n) noexcept override{if(ready)bridge.process(p,ch,n);}
    void processWithSidechain(float* const* p,int ch,int n,const SidechainContext& context) noexcept override{
        if(ready)bridge.processFloat(p,ch,n,[&](int i,unsigned extra) noexcept{using H=SidechainHistory;const auto pre=context.readWithAdditionalLatency(H::Source::pre,i,extra),ext=context.readWithAdditionalLatency(H::Source::external,i,extra);return eq::KeyPair{{pre.left,pre.right,pre.channels},{ext.left,ext.right,ext.channels}};});
    }
private:
    const eq::FixedEQConfiguration configuration;const unsigned reserved;
    eq::AutomaticEQBridge bridge;bool ready=false;
};
}
