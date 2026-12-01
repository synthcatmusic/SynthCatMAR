#include "Source/DSP/Dynamics/ThreeBandPhaseAwareWola.h"
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <random>
#include <vector>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
[[gnu::noinline]] void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
[[gnu::noinline]] void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete[](void* p)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
#endif
static unsigned long long checks=0;static double maxerr=0;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
template<std::size_t N>void test(){using W=ThreeBandPhaseAwareWola<N>;using F=typename W::Frame; W c,d; c.prepare();d.prepare();check(c.latencySamples()==N);std::mt19937 gen(37);std::uniform_real_distribution<double> u(-.7,.7);std::array<F,N> ring{};std::size_t pos=0;
#ifdef SYNTHCAT_TRACK_NEW
tracking=true;allocations=0;
#endif
 for(int i=0;i<50000;++i){if(i==23000){c.reset();d.reset();ring.fill({});pos=0;}F x{u(gen),u(gen)};const double w=(i%1000)/999.;auto z=c.process(x,x,w),zz=d.process(x,x,w);auto expect=ring[pos];ring[pos]=x;pos=(pos+1)%N;check(z==zz);for(int ch=0;ch<2;++ch){auto e=std::abs(z[ch]-expect[ch]);maxerr=std::max(maxerr,e);check(e<1e-12);}}
 c.reset(1.);ring.fill({});pos=0;for(int i=0;i<10000;++i){F x{u(gen),u(gen)},y{u(gen),u(gen)};auto z=c.process(x,y,1.);auto expect=ring[pos];ring[pos]=y;pos=(pos+1)%N;for(int ch=0;ch<2;++ch){auto e=std::abs(z[ch]-expect[ch]);maxerr=std::max(maxerr,e);check(e<1e-12);}}
 c.reset();for(int i=0;i<10000;++i){double x=u(gen),y=u(gen);auto z=c.process({x,x},{y,y},(i%1000)/999.);check(std::isfinite(z[0])&&z[0]==z[1]);}
#ifdef SYNTHCAT_TRACK_NEW
tracking=false;check(allocations==0);
#endif
}
template<std::size_t N>int replay(const char* in,const char* out,int fs){using W=ThreeBandPhaseAwareWola<N>;W c;c.prepare();std::ifstream f(in,std::ios::binary);std::ofstream o(out,std::ios::binary);if(!f||!o)return 2;float row[6];int i=0;const int start=int(std::llround(fs*.3)),len=int(std::llround(fs*.005));while(f.read(reinterpret_cast<char*>(row),sizeof row)){auto z=c.process({row[2],row[3]},{row[4],row[5]},std::clamp(double(i-start+1)/len,0.,1.));o.write(reinterpret_cast<const char*>(z.data()),sizeof(double)*2);++i;}return o?0:3;}
template<std::size_t N>void bench(){using W=ThreeBandPhaseAwareWola<N>;for(int fs:{48000,96000,192000})for(int block:{32,256})for(int active:{0,1}){W c;c.prepare();std::vector<double> times;times.reserve(500);volatile double sink=0;std::uint64_t t=0;for(int k=0;k<550;++k){auto begin=std::chrono::steady_clock::now();for(int i=0;i<block;++i,++t){const double x=std::sin(double(t)*.12),y=std::cos(double(t)*.12);sink=c.process({x,y},{y,-x},active?.5:0.)[0];}auto dt=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()*fs/block*100.;if(k>=50)times.push_back(dt);} (void)sink;std::sort(times.begin(),times.end());double sum=0;for(auto x:times)sum+=x;std::cout<<N<<','<<fs<<','<<block<<','<<active<<','<<sum/times.size()<<','<<times[494]<<','<<times.back()<<','<<std::count_if(times.begin(),times.end(),[](double x){return x>100.;})<<'\n';}}
int main(int argc,char** argv){if(argc==2&&std::string(argv[1])=="--bench"){std::cout<<"fft,fs,block,active,mean_pct,p99_pct,max_pct,over\n";bench<256>();bench<512>();bench<1024>();return 0;}if(argc==5){int n=std::atoi(argv[1]),fs=std::atoi(argv[4]);if(n==256)return replay<256>(argv[2],argv[3],fs);if(n==512)return replay<512>(argv[2],argv[3],fs);if(n==1024)return replay<1024>(argv[2],argv[3],fs);return 2;}
#ifdef SYNTHCAT_TRACK_NEW
void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
#endif
 test<256>();test<512>();test<1024>();std::cout<<checks<<" checks passed, max identity error "<<maxerr<<'\n';}
