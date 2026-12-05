#include "Source/DSP/Dynamics/CompressorBlockCore.h"
#ifdef SYNTHCAT_LEGACY_COMPARE
#include "baseline/CompressorMixCore.h"
#endif
#include <cstdlib>
#include <iostream>
#include <random>
#include <limits>
using namespace synthcat::dynamics;
namespace {
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
void near(double a,double b,double tol=1.e-11){ck(std::isfinite(a)&&std::abs(a-b)<=tol);}
double reference(double x,double threshold,double ratio,double knee,int style){
    const double d=x-threshold;
    double over=std::max(0.,d);
    if(knee>0.&&std::abs(d)<knee/2.)over=(d+knee/2.)*(d+knee/2.)/(2.*knee);
    const double gr=over*(1.-1./ratio);
    if(style==2)return -gr*(gr+3.)/(gr+6.);
    if(style==4)return -gr*gr/(gr+8.);
    return -gr;
}
}
int main(){
    for(int style=0;style<5;++style)for(double th:{-80.,-24.,0.})for(double ratio:{1.,2.,4.,40.})for(double knee:{0.,6.,24.}){
        CompressorCore c;c.configure(48000.,{th,ratio,knee,10.,100.,0.,CompressorStyle(style)});
        double previous=-240.+c.targetGainDb(-240.);
        for(int i=1;i<=1440;++i){const double x=-240.+i*.25,gr=c.targetGainDb(x),y=x+gr;
            near(gr,reference(x,th,ratio,knee,style));ck(gr<=0.&&y>=previous-1.e-10&&y-previous<=.250000001);previous=y;
            if(ratio==1.)ck(gr==0.);
        }
        ck(std::isfinite(c.targetGainDb(std::numeric_limits<double>::quiet_NaN())));
    }
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
        const double alpha=-std::expm1(-1000./(fs*10.));
        std::array<double,5> attack{},release{};
        for(int style=0;style<5;++style){
            CompressorCore c;c.configure(fs,{-24.,4.,0.,10.,100.,0.,CompressorStyle(style)});
            const double target=reference(0.,-24.,4.,0.,style);
            const double demand=std::min(1.,-target/12.);
            const double speed=style==1?1.35:style==2?.65:style==3?1.8+1.2*demand:style==4?.8:1.;
            const double coeff=alpha*speed/(1.+(speed-1.)*alpha);
            c.advanceLevelDb(0.);near(c.gainDb(),target*coeff);
            const int n=int(fs*.01);
            for(int i=1;i<n;++i)c.advanceLevelDb(0.);
            near(c.gainDb(),target*(1.-std::pow(1.-coeff,n)),2.e-8);
            attack[style]=c.gainDb()/target;
            for(int i=0;i<int(fs*.6);++i)c.advanceLevelDb(0.);
            const auto before=c.gainDb();
            for(int i=0;i<int(fs*.1);++i)c.advanceLevelDb(-100.);
            release[style]=c.gainDb()/before;
            ck(release[style]>=0.&&release[style]<1.);
        }
        ck(attack[3]>attack[1]&&attack[1]>attack[0]&&attack[0]>attack[4]&&attack[4]>attack[2]);
        ck(release[2]>release[0]&&release[3]<release[0]);
        std::mt19937 rng(1701);
        CompressorMixCore a,b;a.prepare(fs,{},30.);b.prepare(fs,{},30.);
#ifdef SYNTHCAT_LEGACY_COMPARE
        legacy::dynamics::CompressorMixCore old;old.prepare(fs,{},30.);
#endif
        for(int i=0;i<64000;++i){
            if(i%257==0){CompressorSettings s{-double(rng()%80),1.+rng()%40,double(rng()%25),.01+rng()%100,1.+rng()%5000,double(rng()%2),CompressorStyle(i<32000?0:rng()%5)};
                a.setDynamicsTargets(s);b.setDynamicsTargets(s);
#ifdef SYNTHCAT_LEGACY_COMPARE
                old.setDynamicsTargets({s.thresholdDb,s.ratio,s.kneeDb,s.attackMs,s.releaseMs,s.autoRelease});
#endif
            }
            if(i%503==0){CompressorMixSettings s{double(int(rng()%49)-24),double(rng()%101)/100.,double(rng()%101)/100.,rng()%2?DetectorMode::Peak:DetectorMode::RMS};a.setTargets(s);b.setTargets(s);
#ifdef SYNTHCAT_LEGACY_COMPARE
                old.setTargets({s.makeupDb,s.mix,s.link,s.mode==DetectorMode::Peak?legacy::dynamics::DetectorMode::Peak:legacy::dynamics::DetectorMode::RMS});
#endif
            }
            const float l=float(int(rng()%2001)-1000)/1000.f,r=float(int(rng()%2001)-1000)/1000.f;
            auto v=a.process(l,r),w=b.process(r,l);
            ck(std::isfinite(v.left)&&std::isfinite(v.right)&&v.wetGain.left>=0.&&v.wetGain.left<=1.&&v.wetGain.right>=0.&&v.wetGain.right<=1.);
            ck(v.left==w.right&&v.right==w.left&&v.wetGain.left==w.wetGain.right&&v.wetGain.right==w.wetGain.left);
#ifdef SYNTHCAT_LEGACY_COMPARE
            if(i<32000){auto o=old.process(l,r);ck(v.left==o.left&&v.right==o.right&&v.wetGain.left==o.wetGain.left&&v.wetGain.right==o.wetGain.right);}
#endif
        }
        // Repeated retargeting with a stable key: no envelope reset at switches.
        CompressorMixCore c;c.prepare(fs,{-24.,4.,6.,10.,100.,1.},30.,{0.,1.,1.,DetectorMode::Peak});
        double last=1.;
        for(int i=0;i<int(fs*.5);++i)last=c.process(.5f,.5f).wetGain.left;
        for(int i=0;i<int(fs*.25);++i){if(i%131==0)c.setDynamicsTargets({-24.,4.,6.,10.,100.,1.,CompressorStyle(rng()%5)});
            const auto v=c.process(.5f,.5f);ck(std::abs(v.wetGain.left-last)<.01&&v.wetGain.left==v.wetGain.right);last=v.wetGain.left;}
        for(int style=0;style<5;++style){c.prepare(fs,{-24.,4.,6.,10.,100.,1.,CompressorStyle(style)},30.,{0.,0.,1.,DetectorMode::Peak});auto v=c.process(.125f,-.5f);ck(v.left==.125f&&v.right==-.5f);}
    }
    std::cout<<checks<<" checks passed\n";
}
