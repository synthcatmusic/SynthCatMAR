#include "Source/DSP/Dynamics/TransientShaperBlockCore.h"
#include "Source/DSP/Dynamics/TransientShaperPresets.h"
#include "baseline/TransientShaperBlockCore.h"
#include <array>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <vector>
using namespace synthcat::dynamics;
using Clock=std::chrono::steady_clock;
void check(bool v){if(!v){std::cerr<<"audit failed\n";std::exit(1);}}
struct Signal {std::vector<float> l,r;};
Signal fixture(int fs){
    const int n=fs*8;Signal s{std::vector<float>(n),std::vector<float>(n)};
    unsigned rng=12345;
    for(int i=0;i<n;++i){
        const double t=double(i)/fs,beat=std::fmod(t,.5),off=std::fmod(t+.25,.5);
        rng=1664525u*rng+1013904223u;
        const double noise=double(rng)/4294967296.-.5;
        const double kick=.36*std::exp(-beat*23)*std::sin(6.283185307179586*(48*beat+2*(1-std::exp(-beat*50))));
        const double snare=.21*noise*std::exp(-off*36);
        const double bass=.13*std::sin(6.283185307179586*110*t)*(.3+.7*std::exp(-beat*4));
        const double pad=.065*std::sin(6.283185307179586*330*t)+.04*std::sin(6.283185307179586*440*t);
        const double gate=t<7.5?1.:0.;
        s.l[i]=static_cast<float>(gate*(kick+snare+bass+pad));s.r[i]=static_cast<float>(gate*(kick-snare*.7+bass+pad*.65));
    }return s;
}
struct Result {double ns=0,peak=0,rms=0,attack=0,tail=0;std::uint64_t over=0;double p95=0,max=0;};
template<class Core,class Settings> Result run(const Signal& s,int fs,int bs,Settings settings,double wet,Signal& dest){
    Core core;check(core.prepare(fs,2,settings,wet));dest=s;
    std::vector<double> timings;timings.reserve((s.l.size()+bs-1)/bs);
    for(std::size_t i=0;i<s.l.size();i+=bs){
        const int n=static_cast<int>(std::min<std::size_t>(bs,s.l.size()-i));float* p[]{dest.l.data()+i,dest.r.data()+i};
        const auto start=Clock::now();const bool ok=core.process(p,2,n);const double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count();check(ok);timings.push_back(ns);
    }
    Result r;double total=0.,energy=0.,a=0.,b=0.;std::size_t na=0,nb=0;
    for(std::size_t i=0;i<dest.l.size();++i){
        const double l=dest.l[i],rr=dest.r[i];check(std::isfinite(l)&&std::isfinite(rr));
        r.peak=std::max({r.peak,std::abs(l),std::abs(rr)});const double e=(l*l+rr*rr)*.5;energy+=e;
        const double phase=std::fmod(double(i)/fs,.5);if(phase<.04){a+=e;++na;}else if(phase>.12&&phase<.23){b+=e;++nb;}
    }
    for(double v:timings){total+=v;if(v>1.e9*bs/fs)++r.over;}
    std::sort(timings.begin(),timings.end());r.ns=total/dest.l.size();r.p95=timings[static_cast<std::size_t>(std::ceil(.95*timings.size()))-1];r.max=timings.back();
    r.rms=std::sqrt(energy/dest.l.size());r.attack=std::sqrt(a/na);r.tail=std::sqrt(b/nb);return r;
}
int main(){
    std::cout<<std::setprecision(10)<<"rate,block,preset,pair,base_ns,candidate_ns,ratio,base_p95_us,candidate_p95_us,base_max_us,candidate_max_us,base_over,candidate_over,peak,rms,attack_rms,tail_rms\n";
    std::uint64_t frames=0;
    for(int fs:{48000,96000,192000}){
        const auto s=fixture(fs);
        for(int bs:{128,512})for(unsigned p:{0u,1u,2u,3u,4u,5u})for(int pair=0;pair<4;++pair){
            const auto v=transientShaperPresets[p].values;Signal a,b;Result ra,rb;
            const auto A=[&]{ra=run<baseline::dynamics::TransientShaperBlockCore>(s,fs,bs,baseline::dynamics::TransientSettings{v[0],v[1]},v[2]/100.,a);};
            const auto B=[&]{rb=run<TransientShaperBlockCore>(s,fs,bs,TransientSettings{v[0],v[1]},v[2]/100.,b);};
            if(pair%2==0){A();B();}else{B();A();}
            check(std::memcmp(a.l.data(),b.l.data(),a.l.size()*sizeof(float))==0&&std::memcmp(a.r.data(),b.r.data(),a.r.size()*sizeof(float))==0);
            if(!p)check(std::memcmp(s.l.data(),b.l.data(),s.l.size()*sizeof(float))==0&&std::memcmp(s.r.data(),b.r.data(),s.r.size()*sizeof(float))==0);
            frames+=s.l.size();
            std::cout<<fs<<','<<bs<<','<<p<<','<<pair<<','<<ra.ns<<','<<rb.ns<<','<<rb.ns/ra.ns<<','<<ra.p95/1000<<','<<rb.p95/1000<<','<<ra.max/1000<<','<<rb.max/1000<<','<<ra.over<<','<<rb.over<<','<<rb.peak<<','<<rb.rms<<','<<rb.attack<<','<<rb.tail<<'\n';
        }
    }
    std::cerr<<frames<<" stereo frames exactly matched against pre-history baseline\n";
}
