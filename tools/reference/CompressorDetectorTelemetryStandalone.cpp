#include "Source/DSP/Dynamics/CompressorDetectorTelemetry.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <thread>
using namespace synthcat::dynamics;
int main(){
    unsigned checks=0;
    auto ck=[&](bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}};
    CompressorDetectorTelemetry t;CompressorDetectorTelemetry::Snapshot s;
    ck(!t.read(s)&&s.sequence==0&&s.peakDb==-240.f);
    CompressorDetectorLevels a;
    a.observe(false,-30.);a.observe(false,-50.);a.observe(true,-40.);
    a.observe(true,std::numeric_limits<double>::quiet_NaN());
    ck(a.peakDb==-30.&&a.rmsDb==-40.);
    a.observe(false,500.);ck(a.peakDb==120.);
    for(int i=0;i<36000;++i){
        const double v=-240.+i*.01;
        t.publish({v,-120.-v*.5});
        ck(t.read(s));ck(s.sequence==unsigned(i+1));
        ck(std::abs(s.peakDb-v)<.0051);
        ck(std::abs(s.rmsDb-(-120.-v*.5))<.0051);
    }
    t.invalidate();ck(!t.read(s)&&s.sequence==0);
    t.publish({std::numeric_limits<double>::infinity(),-500.});
    ck(t.read(s)&&s.sequence==36001&&s.peakDb==-240.f&&s.rmsDb==-240.f);
    // Stress coherent pairs while one writer updates the mailbox.
    CompressorDetectorTelemetry concurrent;std::atomic<bool> done{false},valid{true};
    std::thread writer([&]{
        for(int i=0;i<200000;++i){const double v=double(i%101)-100.;concurrent.publish({v,v-20.});}
        done.store(true,std::memory_order_release);
    });
    do{if(concurrent.read(s)&&std::abs(s.peakDb-s.rmsDb-20.f)>.001f)valid.store(false);}while(!done.load(std::memory_order_acquire));
    writer.join();ck(valid.load());ck(concurrent.read(s)&&s.sequence==200000);
    std::cout<<checks<<" checks passed\n";
}
