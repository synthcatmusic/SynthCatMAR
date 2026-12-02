#include "Source/DSP/Dynamics/ThreeBandCrossoverReference.h"
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <string>
using C=synthcat::dynamics::ThreeBandCrossoverReference;
static unsigned long long checks=0;
static void check(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
int main(int argc,char** argv){
    if(argc==4){
        const double fs=std::stod(argv[1]),lo=std::stod(argv[2]),hi=std::stod(argv[3]);C c;
        if(!c.prepare(fs,lo,hi))return 2;
        std::cout<<std::setprecision(17)<<"input,low,mid,high\n";
        unsigned rng=12345;
        for(std::size_t i=0;i<4*c.latencySamples()+513;++i){
            rng=1664525u*rng+1013904223u;
            const float x=i==0?1.f:i<2*c.latencySamples()+1?0.f:static_cast<float>(static_cast<double>(rng)/4294967296.-.5);
            const auto y=c.process(x);std::cout<<x<<','<<y.low<<','<<y.mid<<','<<y.high<<'\n';
        }return 0;
    }
    C unprepared;check(unprepared.latencySamples()==0);check(unprepared.process(1.f).low==0.);
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(auto f:{std::array<double,2>{150.,1500.},{180.,2500.},{800.,8000.}}){
        C c,other;check(c.prepare(fs,f[0],f[1]));check(other.prepare(fs,f[0],f[1]));
        const auto m=c.latencySamples();check(m==static_cast<std::size_t>(std::llround(fs*.02)));
        check(!c.prepare(fs,800.,700.));check(!c.prepare(std::numeric_limits<double>::quiet_NaN()));check(c.latencySamples()==m);
        std::vector<float> x(4*m+517);std::mt19937 rng(42);std::uniform_real_distribution<float>d(-1.f,1.f);
        for(auto& v:x)v=d(rng);
        x[0]=1.f;x[1]=std::numeric_limits<float>::infinity();x[2]=std::numeric_limits<float>::quiet_NaN();
        for(std::size_t i=0;i<x.size();++i){
            const auto y=c.process(x[i]),z=other.process(0.f);
            const double expected=i<m||!std::isfinite(x[i-m])?0.:x[i-m];
            check(std::isfinite(y.low)&&std::isfinite(y.mid)&&std::isfinite(y.high));
            check(std::abs((y.low+y.mid)+y.high-expected)<=4.e-15);
            check(z.low==0.&&z.mid==0.&&z.high==0.);
        }
        c.reset();other.reset();
        for(std::size_t i=0;i<2*m+1;++i){
            const auto y=c.process(i==0?1.f:0.f),z=other.process(i==0?1.f:0.f);
            check(y.low==z.low&&y.mid==z.mid&&y.high==z.high);
            const auto k=std::min(i,2*m-i);
            check(std::abs(y.low-c.lowerHalf()[k])<=1.e-16);
            check(std::abs(y.mid-(c.upperHalf()[k]-c.lowerHalf()[k]))<=1.e-16);
            check(std::abs(y.high-((i==m?1.:0.)-c.upperHalf()[k]))<=1.e-16);
        }
    }
    std::cout<<checks<<" checks passed\n";
}
