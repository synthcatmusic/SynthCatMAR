#pragma once
#include "../Chain/ProcessingModule.h"
#include "InteractiveMinimumEQBridge.h"
namespace synthcat::dsp {
// Dedicated native probe, not registered by the factory. No sidechain use.
class InteractiveMinimumEQModule final:public ProcessingModule {
public:
    using Submit=eq::InteractiveMinimumEQBridge::Submit;
    InteractiveMinimumEQModule(eq::FixedEQConfiguration initial,unsigned budget):configuration(std::move(initial)),reserved(budget){}
    void prepare(double sr,int,int ch) override {ready=ch>0&&bridge.prepare(sr,static_cast<unsigned>(ch),reserved,configuration);}
    void reset() noexcept override {if(ready)bridge.reset();}
    void process(float* const* p,int ch,int n) noexcept override {if(ready)bridge.process(p,ch,n);}
    int getLatencySamples() const noexcept override {return ready?static_cast<int>(bridge.latencySamples()):0;}
    bool isReady() const noexcept{return ready;}
    Submit submit(const eq::FixedEQConfiguration& c) noexcept{return ready?bridge.submit(c):Submit::invalid;}
    std::uint64_t appliedRevision() const noexcept{return ready?bridge.appliedRevision():0;}
private:
    const eq::FixedEQConfiguration configuration;const unsigned reserved;
    eq::InteractiveMinimumEQBridge bridge;bool ready=false;
};
}
