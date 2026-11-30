#include "Source/DSP/Dynamics/CompressorMixCore.h"
#include <cstdlib>
#include <iostream>
#include <random>
using namespace synthcat::dynamics;
unsigned long long checks=0;
void check(bool ok) { ++checks; if(!ok){ std::cerr<<"FAIL "<<checks<<'\n'; std::exit(1); } }
void near(double a,double b,double tol=2e-6) { check(std::isfinite(a)&&std::abs(a-b)<=tol); }
int main() {
    for(double fs : {8000.,44100.,48000.,88200.,96000.,192000.,384000.}) {
        const CompressorSettings unity{-18,1,6,10,100};
        CompressorMixCore c; c.prepare(fs,unity,30,{0,0,1,DetectorMode::Peak});
        const auto dry=c.process(-0.0f,0.75f); check(std::signbit(dry.left)); near(dry.right,.75,0);
        const int n=static_cast<int>(std::round(fs*.020));
        const CompressorMixSettings target{12,.5,0,DetectorMode::RMS};
        for(int i=1;i<=n;++i) {
            c.setTargets(target); // repeated target must not restart ramp
            const double a=static_cast<double>(i)/n, m=.5*a;
            near(c.process(.25f,-.5f).left,.25*(1-m+m*std::pow(10.,12*a/20)));
        }
        near(c.process(.25f,-.5f).right,-.5*(.5+.5*std::pow(10.,12./20)));
        // Reverse from an in-flight value, and snap on reset.
        c.setTargets({-12,0,1,DetectorMode::Peak});
        for(int i=0;i<n/2;++i) c.process(.25f,.5f);
        c.setTargets(target); c.reset();
        near(c.process(.25f,.5f).left,.25*(.5+.5*std::pow(10.,12./20)));
        c.prepare(fs,unity,30,{24,1,1,DetectorMode::Peak});
        const auto huge=c.process(std::numeric_limits<float>::max(),std::numeric_limits<float>::infinity());
        near(huge.left,std::numeric_limits<float>::max(),0); near(huge.right,0,0);
        const CompressorSettings s{-20,4,0,10,100};
        CompressorMixCore a,b; a.prepare(fs,s,30,{0,1,0,DetectorMode::Peak}); b.prepare(fs,s,30,{0,1,0,DetectorMode::Peak});
        StereoCompressorCore ref; ref.configure(fs,s,30);
        std::mt19937 rng(134); std::uniform_real_distribution<float> sample(-1,1);
        for(int i=0;i<16384;++i) {
            const float l=sample(rng),r=sample(rng);
            if(i==4096) { a.setTargets({6,.75,1,DetectorMode::RMS}); b.setTargets({6,.75,1,DetectorMode::RMS}); }
            const double f=std::clamp(static_cast<double>(i-4095)/n,0.,1.);
            const auto g=ref.processBlend(l,r,f,f);
            const double m=1-.25*f, makeup=std::pow(10.,6*f/20);
            const auto x=a.process(l,r), y=b.process(r,l);
            near(x.left,l*(1-m+m*g.left*makeup)); near(x.right,r*(1-m+m*g.right*makeup));
            near(x.left,y.right,0); near(x.right,y.left,0);
        }
    }
    std::cout<<checks<<" checks passed\n";
}
