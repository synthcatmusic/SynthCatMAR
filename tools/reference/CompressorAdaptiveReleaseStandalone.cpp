#include "Source/DSP/Dynamics/CompressorAdaptiveRelease.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
using synthcat::dynamics::CompressorAdaptiveRelease;
namespace {
unsigned long long checks=0;
void ck(bool v){++checks;if(!v){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
void near(double a,double b,double tol){ck(std::isfinite(a)&&std::abs(a-b)<=tol);}
}
int main(){
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
        for(double ms:{1.,10.,100.,500.,5000.}){
            auto c=CompressorAdaptiveRelease::prepare(fs,ms);
            const double manual=-std::expm1(-1000./(fs*ms));
            near(c.fast,-std::expm1(-1000./(fs*std::max(1.,ms*.25))),1.e-15);
            near(c.slow,-std::expm1(-1000./(fs*std::min(5000.,ms*4.))),1.e-15);
            CompressorAdaptiveRelease a,b;
            const int n=int(fs*.1);
            for(int i=1;i<=n;++i){
                ck(a.tick(-12.,manual,c,0.)==manual);
                near(a.programmeMemory(),1.-std::exp(-1000.*i/(fs*100.)),2.e-11);
            }
            for(int i=1;i<=n;++i){
                const double coeff=a.tick(0.,manual,c,1.);
                const double expected=(1.-std::exp(-1000.*n/(fs*100.)))*std::exp(-1000.*i/(fs*500.));
                near(a.programmeMemory(),expected,2.e-11);
                near(coeff,c.fast+(c.slow-c.fast)*expected,2.e-11);
                ck(coeff>=c.slow-1.e-15&&coeff<=c.fast+1.e-15);
            }
            // Short versus sustained compression, same target and initial GR.
            a.reset();b.reset();
            for(int i=0;i<int(fs*.01);++i)a.tick(-12.,manual,c,1.);
            for(int i=0;i<int(fs*.5);++i)b.tick(-12.,manual,c,1.);
            double ga=-12.,gb=-12.;
            for(int i=0;i<n;++i){
                auto ca=a.tick(0.,manual,c,1.),cb=b.tick(0.,manual,c,1.);
                ck(ca>=cb);ga+=ca*(0.-ga);gb+=cb*(0.-gb);
                ck(ga>=gb&&ga<=0.&&gb>=-12.);
            }
            ck(ga>gb);
            a.reset();near(a.programmeMemory(),0.,0.);
            near(a.tick(std::numeric_limits<double>::quiet_NaN(),manual,c,1.),c.fast,1.e-15);
        }
        CompressorAdaptiveRelease a,b;std::mt19937 rng(1701);
        for(int i=0;i<20000;++i){
            auto c=CompressorAdaptiveRelease::prepare(fs,1.+rng()%5000);
            double target=-double(rng()%2000)/100.,mix=double(rng()%101)/100.;
            const double manual=(c.fast+c.slow)*.5;
            auto x=a.tick(target,manual,c,mix),y=b.tick(target,manual,c,mix);
            ck(x==y&&std::isfinite(x)&&x>=c.slow-1.e-15&&x<=c.fast+1.e-15);
        }
    }
    std::cout<<checks<<" checks passed\n";
}
