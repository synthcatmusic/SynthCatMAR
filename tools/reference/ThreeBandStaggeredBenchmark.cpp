#include "Source/DSP/Dynamics/ThreeBandCrossoverStaggered.h"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <numeric>
using namespace synthcat::dynamics;
using Clock=std::chrono::steady_clock;
using Frame=ThreeBandCrossoverStaggered::Frame;
using Anchor=ThreeBandCrossoverStaggered::Anchor;
struct Synchronous {
 ThreeBandCrossoverDistributed8 l,r;
 bool prepare(double fs,Anchor a,Anchor b,std::size_t p){return l.prepare(fs,a,b,p)&&r.prepare(fs,a,b,p);}
 void setTargets(double a,double b){l.setTargets(a,b);r.setTargets(a,b);}
 Frame process(float a,float b){return {l.process(a),r.process(b)};}
};
volatile double sink=0.;
struct Result {double mean,p99,max;std::size_t over;};
template<class T> void measure(std::vector<double>& times,double fs,std::size_t p,std::size_t n,std::size_t count){
 T engine;if(!engine.prepare(fs,{150.,1500.},{800.,8000.},p))std::exit(1);
 std::mt19937 rng(42);std::uniform_real_distribution<float> u(-.5f,.5f);std::vector<float> a(n),b(n);for(std::size_t i=0;i<n;++i){a[i]=u(rng);b[i]=u(rng);}double sum=0.;
 for(std::size_t i=0;i<512;++i)for(std::size_t j=0;j<n;++j){auto x=engine.process(a[j],b[j]);sum+=x.left.low+x.right.mid;}
 for(std::size_t i=0;i<count;++i){auto begin=Clock::now();if(i%13==0){const double t=(i%101)/100.;engine.setTargets(t,1.-t);}for(std::size_t j=0;j<n;++j){auto x=engine.process(a[j],b[j]);sum+=x.left.low+x.right.mid;}auto end=Clock::now();times.push_back(std::chrono::duration<double>(end-begin).count()*fs/n*100.);}sink=sum;
}
Result summarize(std::vector<double>& x){std::sort(x.begin(),x.end());return {std::accumulate(x.begin(),x.end(),0.)/x.size(),x[x.size()*99/100],x.back(),static_cast<std::size_t>(x.end()-std::upper_bound(x.begin(),x.end(),100.))};}
int main(){std::cout<<"fs,partition,buffer,old_mean_pct,old_p99_pct,old_max_pct,old_over_budget,new_mean_pct,new_p99_pct,new_max_pct,new_over_budget\n"<<std::setprecision(9);for(double fs:{44100.,96000.,192000.})for(std::size_t p:{128u,256u,512u})for(std::size_t n:{32u,64u,256u}){std::vector<double> a,b;a.reserve(5000);b.reserve(5000);measure<Synchronous>(a,fs,p,n,2500);measure<ThreeBandCrossoverStaggered>(b,fs,p,n,2500);measure<ThreeBandCrossoverStaggered>(b,fs,p,n,2500);measure<Synchronous>(a,fs,p,n,2500);const auto x=summarize(a),y=summarize(b);std::cout<<fs<<','<<p<<','<<n<<','<<x.mean<<','<<x.p99<<','<<x.max<<','<<x.over<<','<<y.mean<<','<<y.p99<<','<<y.max<<','<<y.over<<std::endl;}}
