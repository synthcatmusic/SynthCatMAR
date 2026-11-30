#include "Source/DSP/Dynamics/CompressorMixCore.h"
#include <array>
#include <cstdlib>
#include <iostream>
#include <random>
using namespace synthcat::dynamics;
namespace {
unsigned long long checks=0;
void check(bool ok) { ++checks; if(!ok){ std::cerr<<"FAIL "<<checks<<'\n'; std::exit(1); } }
using Five=std::array<double,5>;
Five coefficients(double fs, CompressorSettings s) {
    return {s.thresholdDb,1/s.ratio-1,s.kneeDb,1-std::exp(-1000/(fs*s.attackMs)),1-std::exp(-1000/(fs*s.releaseMs))};
}
struct Line {
    Five from{}, to{}, value{}; int position=0, length=1;
    void start(Five v,int n) { if(v==to) return; from=value; to=v; position=0; length=n; }
    void tick() { if(position<length) ++position; double f=double(position)/length;
        for(unsigned j=0;j<value.size();++j) value[j]=from[j]+f*(to[j]-from[j]); }
};
double target(double level,const Five& c) {
    const double t=c[0], k=c[2], lower=t-k/2, upper=t+k/2;
    if(level<=lower) return 0;
    if(level>=upper) return (level-t)*(1+c[1])+t-level;
    double d=level-lower;
    return lower+d*(1+(1+c[1]*d/k))/2-level;
}
}
int main() {
    for(double fs : {8000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.}) {
        const CompressorSettings s0{-20,4,0,10,100},s1{-45,12,12,2,500},s2{-8,1.3,3,200,30};
        const int n=static_cast<int>(std::round(fs*.020));
        CompressorMixCore core; core.prepare(fs,s0,30,{0,1,1,DetectorMode::Peak});
        Line curve,controls; curve.from=curve.to=curve.value=coefficients(fs,s0);
        controls.from=controls.to=controls.value={0,1,1,0,0};
        double p[2]{}, env[2][3]{}; double a=std::exp(-1000/(fs*30));
        std::mt19937 rng(193); std::uniform_real_distribution<float> d(-1,1);
        for(int i=0;i<24000;++i) {
            if(i==100 || i==100+n/2 || i==100+n*2) {
                bool first=i==100; auto s=first?s1:s2;
                CompressorMixSettings m=first?CompressorMixSettings{9,.4,.3,DetectorMode::RMS}:CompressorMixSettings{-3,.8,.7,DetectorMode::Peak};
                core.setDynamicsTargets(s); core.setTargets(m);
                curve.start(coefficients(fs,s),n); controls.start({m.makeupDb,m.mix,m.link,m.mode==DetectorMode::RMS?1.:0.,0},n);
            }
            curve.tick(); controls.tick();
            float l=d(rng),r=d(rng)*.21f;
            double x=std::abs(l),y=std::abs(r);
            p[0]=a*p[0]+(1-a)*x*x;p[1]=a*p[1]+(1-a)*y*y;
            for(int m=0;m<2;++m) {
                double left=m?std::sqrt(p[0]):x,right=m?std::sqrt(p[1]):y;
                double mag[3]{left,right,std::max(left,right)};
                for(int k=0;k<3;++k) {
                    double t=target(20*std::log10(std::max(mag[k],1e-12)),curve.value);
                    double c=t<env[m][k]?curve.value[3]:curve.value[4];
                    env[m][k]=(1-c)*env[m][k]+c*t;
                }
            }
            const auto v=controls.value;
            auto expected=[&](int k,float input){
                double peak=(1-v[2])*env[0][k]+v[2]*env[0][2], rms=(1-v[2])*env[1][k]+v[2]*env[1][2];
                return input*(1-v[1]+v[1]*std::pow(10,(v[0]+(1-v[3])*peak+v[3]*rms)/20));
            };
            const auto z=core.process(l,r);
            check(std::abs(z.left-expected(0,l))<=2e-6);check(std::abs(z.right-expected(1,r))<=2e-6);
        }
        core.setDynamicsTargets(s0); core.reset(); CompressorMixCore fresh;
        fresh.prepare(fs,s0,30,{-3,.8,.7,DetectorMode::Peak});
        auto x=core.process(.5f,.2f),y=fresh.process(.5f,.2f);check(x.left==y.left && x.right==y.right);
    }
    std::cout<<checks<<" checks passed\n";
}
