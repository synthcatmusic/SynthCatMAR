#include "Source/DSP/Dynamics/CompressorBlockCore.h"
#include "Source/DSP/Dynamics/CompressorLookaheadStatus.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <thread>
using namespace synthcat::dynamics;
int main(){
    unsigned checks=0;
    auto ck=[&](bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}};
    CompressorLookaheadPublication publication;
    ck(!publication.read().available());ck(publication.read().pending(0.));
    ck(CompressorLookaheadStatus::requestedTenths(std::numeric_limits<double>::quiet_NaN())==0);
    ck(CompressorLookaheadStatus::requestedTenths(-100.)==0);ck(CompressorLookaheadStatus::requestedTenths(100.)==200);
    CompressorBlockCore core;
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
        for(int i=0;i<=200;++i){
            // Mirror the host adapter's prepare transaction.
            const float request=float(i)*.1f;
            const int tenth=CompressorLookaheadStatus::requestedTenths(request);
            ck(tenth==i);
            const int samples=CompressorLookahead::samplesFor(fs,tenth*.1);
            publication.invalidate();ck(!publication.read().available());
            ck(core.prepare(fs,2,{},30.,{0.,0.,1.,DetectorMode::Peak},samples));
            publication.publish(tenth,core.latencySamples());
            const auto state=publication.read();
            ck(state.available()&&state.samples==samples&&state.tenths==i&&!state.pending(request));
            const float next=float((i+1)%201)*.1f;
            ck(state.pending(next));
            // Editing a request, processing and reset must not change the prepared delay.
            float l=.25f,r=-.5f;float* p[]{&l,&r};ck(core.process(p,2,1));core.reset();
            ck(core.latencySamples()==samples&&publication.read().samples==samples&&publication.read().pending(next));
        }
    }
    publication.publish(201,0);ck(!publication.read().available());
    publication.publish(0,-1);ck(!publication.read().available());
    publication.publish(0,CompressorLookahead::maxSamples+1);ck(!publication.read().available());
    // Coherent status under one writer and one reader; invalidation is permitted.
    std::atomic<bool> done{false},valid{true};
    std::thread writer([&]{for(int i=0;i<200000;++i){int t=i%201;publication.publish(t,t*24);if(i%7==0)publication.invalidate();}done.store(true,std::memory_order_release);});
    do{const auto v=publication.read();if(v.available()&&(v.tenths<0||v.tenths>200||v.samples!=v.tenths*24))valid.store(false,std::memory_order_relaxed);}while(!done.load(std::memory_order_acquire));
    writer.join();ck(valid.load());
    publication.invalidate();ck(!publication.read().available());
    std::cout<<checks<<" checks passed\n";
}
