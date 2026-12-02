#include "Source/DSP/Dynamics/StereoCompressorCore.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <iomanip>
using namespace synthcat::dynamics;
unsigned long long checks = 0;
double currentRate = 0.;
int currentFrame = -1;
const char* currentCheck = "setup";
void check(bool ok) { ++checks; if (!ok) { std::cerr << "FAIL " << checks << " fs=" << currentRate << " frame=" << currentFrame << " check=" << currentCheck << '\n'; std::exit(1); } }
void near(double a,double b,double tol=2e-10) { if (!std::isfinite(a) || std::abs(a-b)>tol || !std::isfinite(b))
        std::cerr << std::setprecision(17) << "actual=" << a << " expected=" << b << " tolerance=" << tol << '\n';
    check(std::isfinite(a) && std::abs(a-b)<=tol); }
int main() {
    for (double fs : {8000.,44100.,48000.,96000.,192000.,384000.}) {
        currentRate=fs;currentFrame=-1;currentCheck="RMS initialisation";
        StereoCompressorCore c;
        const CompressorSettings s{-20,4,0,10,100};
        c.configure(fs,s,30);
        const int n=static_cast<int>(fs*0.03);
        for (int i=0;i<n;++i) c.process(-0.5,0,DetectorMode::Peak,1);
        near(c.rmsMagnitude(0),0.5*std::sqrt(1-std::exp(-1000.*n/(fs*30))));
        near(c.rmsMagnitude(1),0,0);
        c.reset(); near(c.rmsMagnitude(0),0,0);
        StereoCompressorCore zero,full,mid,swap,changing;
        for(auto* p:{&zero,&full,&mid,&swap,&changing}) p->configure(fs,s,30);
        std::mt19937 rng(919); std::uniform_real_distribution<double> dist(-2,2);
        double power[2]{}, env[2][3]{};
        const double alpha=std::exp(-1000./(fs*30));
        for(int i=0;i<8192;++i) {
            currentFrame=i;
            double l=dist(rng),r=dist(rng)*0.1;
            if(i%257==0) l=std::numeric_limits<double>::quiet_NaN();
            double x=std::isfinite(l)?std::abs(l):0, y=std::abs(r);
            power[0]=alpha*power[0]+(1-alpha)*x*x;
            power[1]=alpha*power[1]+(1-alpha)*y*y;
            for(int m=0;m<2;++m) {
                double a=m?std::sqrt(power[0]):x,b=m?std::sqrt(power[1]):y;
                double d[3]{a,b,std::max(a,b)};
                for(int k=0;k<3;++k) {
                    double level=20*std::log10(std::max(d[k],1e-12));
                    double target=-0.75*std::max(0.,level+20);
                    double tau=target<env[m][k]?10:100;
                    env[m][k]=target+(env[m][k]-target)*std::exp(-1000./(fs*tau));
                }
            }
            int m=(i/113)%2; auto mode=m?DetectorMode::RMS:DetectorMode::Peak;
            auto a=zero.process(l,r,mode,0),b=full.process(l,r,mode,1),d=mid.process(l,r,mode,.37),e=swap.process(r,l,mode,.37);
            double link=(i%101)/100.; auto f=changing.process(l,r,mode,link);
            auto expected=[&](int k,double mix){return std::pow(10.,((1-mix)*env[m][k]+mix*env[m][2])/20);};
            currentCheck="unlinked left"; near(a.left,expected(0,0)); currentCheck="unlinked right"; near(a.right,expected(1,0));
            currentCheck="linked reference"; near(b.left,expected(0,1)); currentCheck="linked equality"; near(b.left,b.right,0);
            currentCheck="partial left"; near(d.left,expected(0,.37)); currentCheck="partial right"; near(d.right,expected(1,.37));
            currentCheck="swap left vs right"; near(e.left,d.right,0); currentCheck="swap right vs left"; near(e.right,d.left,0);
            currentCheck="dynamic link left"; near(f.left,expected(0,link)); currentCheck="dynamic link right"; near(f.right,expected(1,link));
            currentCheck="full link monotonicity"; check(b.left<=a.left+1e-12 && b.right<=a.right+1e-12);
            currentCheck="gain bounds"; check(d.left>0 && d.left<=1 && d.right>0 && d.right<=1);
        }
        currentCheck="reset"; c.reset(); auto g=c.process(std::numeric_limits<double>::infinity(),0,DetectorMode::RMS,1);
        near(g.left,1,0); near(g.right,1,0);
    }
    std::cout << checks << " checks passed\n";
}
