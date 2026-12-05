#include "Source/DSP/Dynamics/CompressorFilteredKey.h"
#include <iostream>
#include <cstdlib>
#include <random>
using namespace synthcat::dynamics;
int main(){
    unsigned checks=0;
    auto ck=[&](bool v){++checks;if(!v){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}};
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
        CompressorFilteredKey key;key.prepare(fs);
        std::mt19937 rng(1701);std::uniform_real_distribution<double> d(-2.,2.);
        for(int i=0;i<4096;++i){
            double l=d(rng),r=d(rng),a=d(rng),b=d(rng);auto local=key.local(l,r);
            ck(local[0]==l&&local[1]==r);
            ck(key.auxiliary(1,a,b,true,local)==(std::array<double,2>{a,b}));
            ck(key.auxiliary(2,a,b,false,local)==local);
        }
        key.prepare(fs,{true,false,100.,12000.});
        double low=0.,high=0.;const auto n=int(fs);constexpr double pi=3.14159265358979323846;
        for(int i=0;i<n;++i){
            const double a=std::sin(2.*pi*20.*i/fs),b=std::sin(2.*pi*1000.*i/fs);
            auto local=key.local(a,0.);auto pre=key.auxiliary(1,b,0.,true,local);
            auto missing=key.auxiliary(2,0.,0.,false,local);ck(missing==local);ck(pre[1]==0.&&local[1]==0.);
            if(i>=n/2){low+=local[0]*local[0];high+=pre[0]*pre[0];}
        }
        ck(std::sqrt(low/high)<.05);
        // Missing key must select the filtered local waveform, not raw input.
        auto local=key.local(.5,-.5);ck(key.auxiliary(1,0.,0.,false,local)==local);
        // A connected silent key is not a fallback. Reset removes any tail.
        key.reset();local=key.local(.5,-.5);
        auto silent=key.auxiliary(2,0.,0.,true,local);ck(silent[0]==0.&&silent[1]==0.);
        key.setTargets({false,false,100.,12000.});
        for(int i=0;i<int(fs*.02)+2;++i){local=key.local(.3,.4);key.auxiliary(1,0.,0.,false,local);key.auxiliary(2,0.,0.,false,local);}
        local=key.local(.3,.4);ck(local==(std::array<double,2>{.3,.4}));
        ck(key.auxiliary(1,-.8,.7,true,local)==(std::array<double,2>{-.8,.7}));
    }
    std::cout<<checks<<" checks passed\n";
}
