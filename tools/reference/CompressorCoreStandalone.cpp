#include "Source/DSP/Dynamics/CompressorCore.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
using synthcat::dynamics::CompressorCore;
using synthcat::dynamics::CompressorSettings;
namespace {
unsigned long long checks = 0;
void check(bool ok, const char* message) {
    ++checks;
    if (!ok) { std::cerr << "FAIL: " << message << " at check " << checks << '\n'; std::exit(1); }
}
void near(double a, double b, double tol, const char* message) {
    check(std::isfinite(a) && std::abs(a-b) <= tol, message);
}
void curves() {
    CompressorCore c;
    for (double t : {-80., -42., -18., 0.})
    for (double r : {1., 1.01, 2., 4., 40.})
    for (double w : {0., 0.01, 6., 24.}) {
        c.configure(48000, {t,r,w,10,100});
        double previous = -240., previousGain = c.targetGainDb(previous);
        for (int i=1; i<=1440; ++i) {
            double x = -240. + i*0.25, g = c.targetGainDb(x);
            check(g <= 0 && g <= previousGain+1e-12, "gain monotonicity");
            check(x+g >= previous+previousGain-1e-12, "output monotonicity");
            if (r==1.) near(g,0,0,"unity target");
            previous=x; previousGain=g;
        }
        for (double edge : {t-w/2,t+w/2}) {
            double a=c.targetGainDb(edge-1e-7), b=c.targetGainDb(edge+1e-7);
            check(std::abs(a-b)<=2.1e-7,"knee continuity");
        }
    }
}
void steps() {
    CompressorCore c;
    for (double fs : {8000.,44100.,48000.,96000.,192000.,384000.})
    for (double attack : {0.01,10.,1000.})
    for (double release : {1.,100.,5000.}) {
        c.configure(fs, {-20,4,0,attack,release}); c.reset();
        int n=std::max(1,static_cast<int>(std::round(fs*attack/1000)));
        double last=0;
        for (int i=0;i<n;++i) {
            c.processDetector(-1.); double g=c.gainDb();
            check(g<=last && g>=-15.,"attack direction"); last=g;
        }
        near(last,-15.*(-std::expm1(-1000.*n/(fs*attack))),2e-8,"attack closed form");
        n=std::max(1,static_cast<int>(std::round(fs*release/1000)));
        double initial=last;
        for (int i=0;i<n;++i) {
            c.processDetector(0); double g=c.gainDb();
            check(g>=last && g<=0.,"release direction"); last=g;
        }
        near(last,initial*std::exp(-1000.*n/(fs*release)),2e-8,"release closed form");
        c.reset(); near(c.gainDb(),0,0,"reset");
    }
}
void extremeAndPartition() {
    CompressorCore a,b;
    const double nan=std::numeric_limits<double>::quiet_NaN(), inf=std::numeric_limits<double>::infinity();
    near(a.detectorDb(nan),-240,0,"NaN detector"); near(a.detectorDb(-inf),-240,0,"infinite detector");
    near(a.detectorDb(std::numeric_limits<double>::max()),120,1e-12,"finite detector cap");
    near(a.detectorDb(std::numeric_limits<double>::denorm_min()),-240,1e-12,"detector floor");
    a.configure(nan,{nan,nan,nan,nan,nan}); b.configure(48000,{});
    near(a.processDetector(1),b.processDetector(1),0,"invalid settings fallback");
    a.reset(); b.reset();
    a.configure(1,{-999,999,-1,-1,99999}); b.configure(8000,{-80,40,0,.01,5000});
    near(a.processDetector(-1),b.processDetector(1),0,"clamped settings and sign symmetry");
    a.reset(); b.reset(); a.configure(48000,{}); b.configure(48000,{});
    constexpr int n=32768, interval=127;
    std::mt19937 rng(1701);
    std::uniform_real_distribution<double> amplitude(-4.,4.), threshold(-80.,0.), ratio(1.,40.), knee(0.,24.);
    std::vector<double> samples(n), output(n);
    std::vector<CompressorSettings> settings;
    for (int i=0;i<n;++i) { samples[i]=amplitude(rng); if(i%interval==0) settings.push_back({threshold(rng),ratio(rng),knee(rng),10,100}); }
    for (int i=0;i<n;++i) {
        if(i%interval==0) { double old=a.gainDb(); a.configure(48000,settings[i/interval]); near(a.gainDb(),old,0,"configure retains envelope"); }
        output[i]=a.processDetector(samples[i]); check(output[i]>0 && output[i]<=1,"gain bound");
    }
    for (int start=0;start<n;) {
        int end=std::min(n,start+1+static_cast<int>(rng()%2048));
        for(int i=start;i<end;++i) {
            if(i%interval==0) b.configure(48000,settings[i/interval]);
            near(b.processDetector(-samples[i]),output[i],0,"partition and sign invariance");
        }
        start=end;
    }
}
}
int main() { curves(); steps(); extremeAndPartition(); std::cout << checks << " checks passed\n"; }
