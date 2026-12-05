#include "Source/DSP/Dynamics/CompressorSidechainFilter.h"
#include "baseline/CompressorSidechainFilter.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <cstring>
using namespace synthcat::dynamics;
int main(){
    unsigned long long checks=0;
    auto ck=[&](bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}};
    CompressorSidechainFilter a;legacy::dynamics::CompressorSidechainFilter b;
    std::mt19937 rng(1701);
    for(double fs:{8000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.}){
        a.prepare(fs);b.prepare(fs);
        for(int i=0;i<200000;++i){
            if(i%257==0){const bool h=rng()%2,l=rng()%2;const double hf=10.+rng()%40000,lf=10.+rng()%40000;
                a.setTargets({h,l,hf,lf});b.setTargets({h,l,hf,lf});}
            if(i%10003==0){a.reset();b.reset();}
            if(i%8191==0){const auto invalid=std::numeric_limits<double>::quiet_NaN();a.setTargets({true,true,invalid,invalid});b.setTargets({true,true,invalid,invalid});}
            const double l=i%137==0?-0.:double(int(rng()%2001)-1000)/1000.;
            const double r=i%131==0?std::numeric_limits<double>::infinity():double(int(rng()%2001)-1000)/1000.;
            const auto x=a.process(l,r),y=b.process(l,r);
            ck(std::memcmp(x.data(),y.data(),sizeof(double)*2)==0);
        }
        a.prepare(fs);b.prepare(fs);
        for(int i=0;i<20000;++i){a.setTargets({true,true,100.,10000.});b.setTargets({true,true,100.,10000.});
            const double l=double(int(rng()%2001)-1000)/1000.;auto x=a.process(l,-l),y=b.process(l,-l);
            ck(std::memcmp(x.data(),y.data(),sizeof(double)*2)==0);}
    }
    std::cout<<checks<<" exact stereo frame comparisons passed\n";
}
