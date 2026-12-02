#include "Source/DSP/Dynamics/ThreeBandChebyshevFFT.h"
#include "Source/DSP/Dynamics/ThreeBandTimeVaryingFIR.h"
#include <chrono>
#include <iostream>
#include <iomanip>
#include <random>
#include <cstdlib>
using namespace synthcat::dynamics;
using Clock=std::chrono::steady_clock;
template<class Engine,class Stereo> void bench(Engine& e,const char* name,double fs,std::size_t n,std::size_t p,bool moving,unsigned round){
 e.setTargets(180,2500);e.reset();std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.7f,.7f);std::vector<float> l(n),r(n);for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng);}std::vector<Stereo> out(n);std::vector<double> times;times.reserve(96);double checksum=0.;const double budget=double(n)/fs;
 const auto period=std::max(1u,unsigned(std::llround(fs*.02/n)));
 for(unsigned k=0;k<112;++k){auto t=Clock::now();if(moving&&k%period==0){const bool up=(k/period)%2==0;e.setTargets(up?800:150,up?8000:1500);}if(!e.processBlock(l.data(),r.data(),out.data(),n))std::exit(2);auto v=std::chrono::duration<double>(Clock::now()-t).count()/budget*100.;checksum+=out.back().left.low;if(k>=16)times.push_back(v);}
 double sum=0;unsigned over=0;for(auto v:times){sum+=v;over+=v>100.;}std::sort(times.begin(),times.end());std::cout<<std::setprecision(10)<<fs<<','<<p<<','<<n<<','<<(moving?"sweep":"fixed")<<','<<round<<','<<name<<','<<times.size()<<','<<sum/times.size()<<','<<times[std::size_t(std::ceil(.99*times.size()))-1]<<','<<times.back()<<','<<over<<','<<e.bankBytes()<<','<<checksum<<'\n';
}
int main(){std::cout<<"fs,partition,block,workload,round,engine,callbacks,mean_pct,p99_pct,max_pct,over,bank_bytes,checksum\n";
 for(double fs:{48000.,96000.,192000.})for(std::size_t p:{128u,256u}){ThreeBandChebyshevFFT a;ThreeBandTimeVaryingFIR b;if(!a.prepare(fs,180,2500,p)||!b.prepare(fs,180,2500,10))return 1;
 for(std::size_t n:{32u,256u})for(bool moving:{false,true})for(unsigned rep=0;rep<2;++rep){auto A=[&]{bench<ThreeBandTimeVaryingFIR,ThreeBandTimeVaryingFIR::Stereo>(b,"direct",fs,n,p,moving,rep);};auto B=[&]{bench<ThreeBandChebyshevFFT,ThreeBandChebyshevFFT::Stereo>(a,"cheb_fft",fs,n,p,moving,rep);};if(rep==0){A();B();}else{B();A();}}}
}
