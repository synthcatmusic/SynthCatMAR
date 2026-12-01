#include "Source/DSP/Dynamics/ThreeBandCrossoverDynamicFIR.h"
#include "Source/DSP/Dynamics/ThreeBandCrossoverMinimumPhase.h"
#include "Source/DSP/Dynamics/ThreeBandCrossoverStaggered.h"
#include <chrono>
#include <iostream>
#include <iomanip>
#include <numeric>
#include <random>
#include <cstdlib>
using namespace synthcat::dynamics;
using Clock=std::chrono::steady_clock;
volatile double sink=0.;
struct IIR {ThreeBandCrossoverMinimumPhase c;bool prepare(double fs,std::size_t){return c.prepare(fs);}bool target(double l,double h){return c.setTargets(l,h);}auto process(float l,float r){return c.process(l,r);}};
struct FIR {ThreeBandCrossoverDynamicFIR c;bool prepare(double fs,std::size_t p){return c.prepare(fs,180,2500,p);}bool target(double l,double h){return c.submit(l,h);}auto process(float l,float r){return c.process(l,r);}};
struct Staggered {ThreeBandCrossoverStaggered c;bool prepare(double fs,std::size_t p){return c.prepare(fs,{150,1500},{800,8000},p);}bool target(double l,double h){return c.setTargets((l-150)/650,(h-1500)/6500);}auto process(float l,float r){return c.process(l,r);}};
struct Stats{double mean,p99,max,buildMean,buildMax;size_t over,accepted,attempted;};
template<class T> Stats run(double fs,size_t p,size_t b){T c;if(!c.prepare(fs,p))std::exit(1);std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.7f,.7f);std::vector<float> l(b),r(b);for(size_t j=0;j<b;++j){l[j]=u(rng);r[j]=u(rng);}std::vector<double> times,build;times.reserve(3000);build.reserve(100);size_t accepted=0,attempted=0;double sum=0.;for(size_t i=0;i<3200;++i){if(i>=200&&i%std::max<size_t>(1,size_t(.05*fs/b))==0){++attempted;double a=150.+650.*(i%97)/96.,h=1500.+6500.*(i%83)/82.;auto t=Clock::now();bool ok=c.target(a,h);auto end=Clock::now();if(ok){++accepted;build.push_back(std::chrono::duration<double,std::micro>(end-t).count());}}auto t=Clock::now();for(size_t j=0;j<b;++j){auto y=c.process(l[j],r[j]);sum+=y.left.low+y.right.mid;}auto end=Clock::now();if(i>=200)times.push_back(std::chrono::duration<double>(end-t).count()*fs/b*100.);}sink=sum;std::sort(times.begin(),times.end());return {std::accumulate(times.begin(),times.end(),0.)/times.size(),times[times.size()*99/100],times.back(),build.empty()?0.:std::accumulate(build.begin(),build.end(),0.)/build.size(),build.empty()?0.:*std::max_element(build.begin(),build.end()),size_t(times.end()-std::upper_bound(times.begin(),times.end(),100.)),accepted,attempted};}
void print(const char* type,double fs,size_t p,size_t b,Stats a){std::cout<<type<<','<<fs<<','<<p<<','<<b<<','<<a.mean<<','<<a.p99<<','<<a.max<<','<<a.over<<','<<a.buildMean<<','<<a.buildMax<<','<<a.accepted<<','<<a.attempted<<'\n';}
int main(){std::cout<<"engine,fs,partition,buffer,mean_pct,p99_pct,max_pct,over,submit_mean_us,submit_max_us,accepted,attempted\n"<<std::setprecision(10);for(double fs:{44100.,48000.,96000.,192000.})for(size_t b:{32u,64u,256u}){size_t p=256;print("IIR",fs,p,b,run<IIR>(fs,p,b));print("FIR_dynamic",fs,p,b,run<FIR>(fs,p,b));print("FIR_staggered",fs,p,b,run<Staggered>(fs,p,b));}}
