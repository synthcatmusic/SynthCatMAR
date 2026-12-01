#include "Source/DSP/Dynamics/ThreeBandTimeVaryingFIR.h"
#include <chrono>
#include <iostream>
#include <iomanip>
#include <random>
#include <cstdlib>
using namespace synthcat::dynamics;
using Clock=std::chrono::steady_clock;
int main(){
 std::cout<<"fs,spacing_hz,block,workload,callbacks,mean_pct,p99_pct,max_pct,over,prepare_ms,bank_bytes,checksum\n";
 for(double fs:{44100.,48000.,96000.,192000.})for(unsigned spacing:{5u,10u}){
 ThreeBandTimeVaryingFIR e;auto p=Clock::now();if(!e.prepare(fs,180,2500,spacing))return 1;auto prep=std::chrono::duration<double,std::milli>(Clock::now()-p).count();
 for(std::size_t n:{32u,64u,256u})for(bool moving:{false,true}){
  e.setTargets(180,2500);e.reset();std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.7f,.7f);std::vector<float> l(n),r(n);for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng);}std::vector<ThreeBandTimeVaryingFIR::Stereo> out(n);std::vector<double> times;times.reserve(160);double checksum=0.;const double budget=double(n)/fs;
  for(unsigned k=0;k<180;++k){auto t=Clock::now();if(moving&&k%std::max(1u,unsigned(std::llround(fs*.02/n)))==0){const bool up=(k/std::max(1u,unsigned(std::llround(fs*.02/n))))%2==0;e.setTargets(up?800:150,up?8000:1500);}e.processBlock(l.data(),r.data(),out.data(),n);auto v=std::chrono::duration<double>(Clock::now()-t).count()/budget*100.;checksum+=out.back().left.low;if(k>=20)times.push_back(v);}
  double sum=0;unsigned over=0;for(auto v:times){sum+=v;over+=v>100.;}std::sort(times.begin(),times.end());std::cout<<std::setprecision(10)<<fs<<','<<spacing<<','<<n<<','<<(moving?"sweep":"fixed")<<','<<times.size()<<','<<sum/times.size()<<','<<times[std::size_t(std::ceil(.99*times.size()))-1]<<','<<times.back()<<','<<over<<','<<prep<<','<<e.bankBytes()<<','<<checksum<<'\n';
 }
 }
}
