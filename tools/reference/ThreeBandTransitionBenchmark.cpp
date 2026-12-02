#include "Source/DSP/Dynamics/ThreeBandCrossoverTransition.h"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
using namespace synthcat::dynamics;
using Clock=std::chrono::steady_clock;
using Core=ThreeBandCrossoverTransition;
struct Result {double mean,p99,max;};
// Timing only: two channels, full callback cost; single shared Linux runner.
volatile double sink=0.;
template<class T> Result measure(T& l,T& r,double fs,std::size_t n,std::size_t count,bool automate){
 std::mt19937 rng(42);std::uniform_real_distribution<float> u(-.5f,.5f);std::vector<float> a(n),b(n);for(std::size_t i=0;i<n;++i){a[i]=u(rng);b[i]=u(rng);}std::vector<double> time(count);double sum=0.;
 for(std::size_t i=0;i<512;++i)for(std::size_t j=0;j<n;++j){auto x=l.process(a[j]),y=r.process(b[j]);sum+=x.low+y.mid;}
 for(std::size_t i=0;i<count;++i){auto begin=Clock::now();if constexpr(std::is_same_v<T,Core>){if(automate&&i%13==0){const double t=(i%101)/100.;l.setTargets(t,1.-t);r.setTargets(t,1.-t);}}for(std::size_t j=0;j<n;++j){auto x=l.process(a[j]),y=r.process(b[j]);sum+=x.low+y.mid;}auto end=Clock::now();time[i]=std::chrono::duration<double>(end-begin).count()*fs/n*100.;}sink=sum;std::sort(time.begin(),time.end());double mean=0.;for(auto v:time)mean+=v;return {mean/count,time[(count*99)/100],time.back()};
}
int main(){std::cout<<"fs,partition,buffer,fixed_mean_pct,fixed_p99_pct,fixed_max_pct,transition_mean_pct,transition_p99_pct,transition_max_pct\n"<<std::setprecision(7);for(double fs:{44100.,96000.,192000.})for(std::size_t p:{128u,256u,512u})for(std::size_t n:{32u,64u,256u}){ThreeBandCrossoverFFT a,b;Core c,d;if(!a.prepare(fs,150.,1500.,p)||!b.prepare(fs,150.,1500.,p)||!c.prepare(fs,{150.,1500.},{800.,8000.},p)||!d.prepare(fs,{150.,1500.},{800.,8000.},p))return 1;auto x=measure(a,b,fs,n,2500,false),y=measure(c,d,fs,n,2500,true);std::cout<<fs<<','<<p<<','<<n<<','<<x.mean<<','<<x.p99<<','<<x.max<<','<<y.mean<<','<<y.p99<<','<<y.max<<'\n';}}
