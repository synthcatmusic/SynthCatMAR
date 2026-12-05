#include "Source/DSP/Dynamics/CompressorMixCore.h"
#include <cstdlib>
#include <iostream>
#include <random>
#ifdef SYNTHCAT_LEGACY_COMPARE
#include "baseline/CompressorMixCore.h"
#endif
using namespace synthcat::dynamics;
namespace {
unsigned long long checks=0;
void ck(bool v){++checks;if(!v){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
void near(double a,double b,double tol){ck(std::isfinite(a)&&std::abs(a-b)<=tol);}
}
int main(){
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
        CompressorSettings manual{-24.,2.,0.,1.,100.,0.};
        auto automatic=manual;automatic.autoRelease=1.;
        CompressorCore a,b;a.configure(fs,manual);b.configure(fs,automatic);
        const auto c=CompressorCore::prepareCurve(fs,manual);
        double expected=0.;
        for(int i=0;i<int(fs*.4);++i){
            const double level=i<int(fs*.2)?0.:-80.;
            const double target=level==0.?-12.:0.;
            expected=std::min(0.,expected+(target<expected?c.attack:c.release)*(target-expected));
            a.advanceLevelDb(level);b.advanceLevelDb(level);
            near(a.gainDb(),expected,1.e-12);
            if(i<int(fs*.2))near(a.gainDb(),b.gainDb(),1.e-12);
            ck(std::isfinite(b.gainDb())&&b.gainDb()<=0.&&b.gainDb()>=-12.);
        }
        CompressorMixCore x,y;
        x.prepare(fs,automatic,30.,{0.,1.,.35,DetectorMode::Peak});
        y.prepare(fs,automatic,30.,{0.,1.,.35,DetectorMode::Peak});
        std::mt19937 rng(1701);
        for(int i=0;i<32000;++i){
            if(i%257==0){auto s=manual;s.releaseMs=1.+rng()%5000;s.autoRelease=double(rng()%2);x.setDynamicsTargets(s);y.setDynamicsTargets(s);}
            if(i%503==0){const CompressorMixSettings s{0.,double(rng()%101)/100.,double(rng()%101)/100.,rng()%2?DetectorMode::Peak:DetectorMode::RMS};x.setTargets(s);y.setTargets(s);}
            const float l=float(int(rng()%2001)-1000)/1000.f,r=float(int(rng()%2001)-1000)/1000.f;
            const auto v=x.process(l,r),w=y.process(r,l);
            ck(std::isfinite(v.left)&&std::isfinite(v.right)&&v.wetGain.left>=0.&&v.wetGain.left<=1.&&v.wetGain.right>=0.&&v.wetGain.right<=1.);
            ck(v.left==w.right&&v.right==w.left&&v.wetGain.left==w.wetGain.right&&v.wetGain.right==w.wetGain.left);
        }
        x.prepare(fs,automatic,30.,{0.,0.,1.,DetectorMode::RMS});
        const auto dry=x.process(.125f,-.5f,.8,.2);ck(dry.left==.125f&&dry.right==-.5f&&dry.wetGain.left==dry.wetGain.right);
#ifdef SYNTHCAT_LEGACY_COMPARE
        x.prepare(fs,manual,30.);legacy::dynamics::CompressorMixCore old;old.prepare(fs,{-24.,2.,0.,1.,100.},30.);
        for(int i=0;i<64000;++i){
            if(i%257==0){auto s=manual;s.thresholdDb=-double(rng()%80);s.ratio=1.+rng()%40;s.kneeDb=rng()%25;s.attackMs=1.+rng()%100;s.releaseMs=1.+rng()%5000;x.setDynamicsTargets(s);old.setDynamicsTargets({s.thresholdDb,s.ratio,s.kneeDb,s.attackMs,s.releaseMs});}
            if(i%503==0){const CompressorMixSettings s{double(int(rng()%49)-24),double(rng()%101)/100.,double(rng()%101)/100.,rng()%2?DetectorMode::Peak:DetectorMode::RMS};x.setTargets(s);old.setTargets({s.makeupDb,s.mix,s.link,s.mode==DetectorMode::Peak?legacy::dynamics::DetectorMode::Peak:legacy::dynamics::DetectorMode::RMS});}
            const float l=float(int(rng()%2001)-1000)/1000.f,r=float(int(rng()%2001)-1000)/1000.f;
            const auto v=x.process(l,r);const auto w=old.process(l,r);
            ck(v.left==w.left&&v.right==w.right&&v.wetGain.left==w.wetGain.left&&v.wetGain.right==w.wetGain.right);
        }
#endif
    }
    std::cout<<checks<<" checks passed\n";
}
