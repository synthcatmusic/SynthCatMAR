#include "Source/DSP/Dynamics/ThreeBandCrossoverDynamicFIRStaggered.h"
#include "Source/DSP/Dynamics/ThreeBandCrossoverDynamicFIRDistributed.h"
#include <chrono>
#include <thread>
#include <atomic>
#include <iostream>
#include <iomanip>
#include <numeric>
#include <random>
#include <cstdlib>
using namespace synthcat::dynamics;
using Clock=std::chrono::steady_clock;
volatile double sink=0.;
// Saturated request workload: a real producer retries until accepted, no audio-thread submit.
// This is an unpaced isolated benchmark, not a simulated DAW or matched activation counts.
template<class Engine> void run(const char* type,double fs,size_t b){
 Engine c;if(!c.prepare(fs,180,2500,256))std::exit(1);
 std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.7f,.7f);std::vector<float> l(b),r(b);for(size_t j=0;j<b;++j){l[j]=u(rng);r[j]=u(rng);}
 std::vector<double> times;times.reserve(3000);std::atomic<bool> stop{false},started{false};unsigned accepted=0;double sum=0.;
 std::thread producer([&]{while(!stop.load(std::memory_order_acquire)){if(c.submit(150.+(accepted*17)%651,1500.+(accepted*43)%6501)){++accepted;started.store(true,std::memory_order_release);}else std::this_thread::sleep_for(std::chrono::microseconds(20));}});
 while(!started.load(std::memory_order_acquire))std::this_thread::yield();
 for(size_t i=0;i<3200;++i){auto t=Clock::now();for(size_t j=0;j<b;++j){auto y=c.process(l[j],r[j]);sum+=y.left.low+y.right.mid;}auto end=Clock::now();if(i>=200)times.push_back(std::chrono::duration<double>(end-t).count()*fs/b*100.);}
 stop.store(true,std::memory_order_release);producer.join();sink=sum;std::sort(times.begin(),times.end());std::cout<<type<<','<<fs<<','<<b<<','<<std::accumulate(times.begin(),times.end(),0.)/times.size()<<','<<times[times.size()*99/100]<<','<<times.back()<<','<<(times.end()-std::upper_bound(times.begin(),times.end(),100.))<<','<<accepted<<'\n';
}
int main(){std::cout<<"engine,fs,buffer,mean_pct,p99_pct,max_pct,over,accepted_total\n"<<std::setprecision(10);for(double fs:{48000.,192000.})for(size_t b:{32u,64u,256u}){run<ThreeBandCrossoverDynamicFIRDistributed>("old_A",fs,b);run<ThreeBandCrossoverDynamicFIRStaggered>("new_B",fs,b);run<ThreeBandCrossoverDynamicFIRStaggered>("new_B",fs,b);run<ThreeBandCrossoverDynamicFIRDistributed>("old_A",fs,b);}}
