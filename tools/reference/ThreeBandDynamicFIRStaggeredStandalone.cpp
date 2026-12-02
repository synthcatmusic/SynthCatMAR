#include "Source/DSP/Dynamics/ThreeBandCrossoverDynamicFIRStaggered.h"
#include "Source/DSP/Dynamics/ThreeBandCrossoverFFT.h"
#include <iostream>
#include <random>
#include <thread>
#include <limits>
#include <cstdlib>
#include <iomanip>
#include <new>
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
using namespace synthcat::dynamics;
using D=ThreeBandCrossoverDynamicFIRStaggered;
static unsigned long long checks=0;static double worst=0.;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
static void cmp(D::Bands y,D::Bands a,D::Bands b,double w,double dry){auto expected=[&](double l,double r){return l+(r-l)*w;};double e=std::max({std::abs(y.low-expected(a.low,b.low)),std::abs(y.mid-expected(a.mid,b.mid)),std::abs(y.high-expected(a.high,b.high))});worst=std::max(worst,e);check(e<2e-12);check(std::abs(y.low+y.mid+y.high-dry)<2e-12);}
int main(){
#ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* ptr=f(8);tracking=false;::operator delete(ptr);check(allocations==1);allocations=0;
#endif
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u}){
  D d;check(d.prepare(fs,180,2500,p));check(!d.prepare(fs));check(!d.submit(NAN,2500));auto lat=d.latencySamples(),fade=d.fadeSamples();
  std::array<ThreeBandCrossoverFFT,3> a,b;const double lo[]{180.,210.,773.4},hi[]{2500.,5600.,1523.7};for(int k=0;k<3;++k)check(a[k].prepare(fs,lo[k],hi[k],p)&&b[k].prepare(fs,lo[k],hi[k],p));
  const auto adopt=(lat/p+8)*p, first=adopt+2*p+p/2, second=((first+fade+p-1)/p)*p+2*p+p/2;const auto count=second+fade+lat+3*p;
  std::vector<float> l(count),r(count);std::mt19937 rng(43);std::uniform_real_distribution<float> u(-1.,1.);
  for(std::size_t i=0;i<count;++i){l[i]=u(rng);r[i]=u(rng)*.7f;if(i==7)l[i]=NAN;if(i==13)r[i]=INFINITY;}
  for(std::size_t i=0;i<count;++i){if(i==adopt-19){check(d.submit(lo[1],hi[1]));check(!d.submit(lo[2],hi[2]));}if(i==adopt+11)check(d.submit(lo[2],hi[2]));
   std::array<D::Bands,3> al,ar;for(int k=0;k<3;++k){al[k]=a[k].process(l[i]);ar[k]=b[k].process(r[i]);}
#ifdef SYNTHCAT_TRACK_NEW
   tracking=true;
#endif
   auto y=d.process(l[i],r[i]);
#ifdef SYNTHCAT_TRACK_NEW
   tracking=false;
#endif
   int k=i<second?0:1;double w=i<first?0.:i<second?std::min(1.,double(i-first+1)/fade):std::min(1.,double(i-second+1)/fade);
   auto f=[](float x){return std::isfinite(x)?x:0.f;};cmp(y.left,al[k],al[k+1],w,i<lat?0.:f(l[i-lat]));cmp(y.right,ar[k],ar[k+1],w,i<lat?0.:f(r[i-lat]));
  }
  d.reset();a[2].reset();b[2].reset();for(std::size_t i=0;i<lat+2*p;++i){float x=i==0?1.f:0.f;auto y=d.process(x,x);auto z=a[2].process(x);cmp(y.left,z,z,0.,i==lat?1.:0.);cmp(y.right,z,z,0.,i==lat?1.:0.);}
 }
 // Quiescent reset in pending, single-channel warmup, dual warmup,
 // mid-fade, completed fade, and with an additional ready request.
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u}){
  const auto fade=std::size_t(std::llround(fs*.020));
  for(auto stop:{p/4,p+p/4,p+p/2+1,2*p+p/4,3*p+p/2+fade/2,4*p+fade}){
   D d;check(d.prepare(fs,180.,2500.,p));check(d.submit(773.4,1523.7));
   for(std::size_t i=0;i<stop;++i){auto y=d.process(.25f,.25f);check(std::abs(y.left.low-y.right.low)<2e-12&&std::abs(y.left.mid-y.right.mid)<2e-12&&std::abs(y.left.high-y.right.high)<2e-12);}
   if(stop>=p)check(d.submit(320.,6800.));
   d.reset();ThreeBandCrossoverFFT ref;check(ref.prepare(fs,stop<p?180.:773.4,stop<p?2500.:1523.7,p));
   auto lat=d.latencySamples();
   for(std::size_t i=0;i<lat+3*p;++i){float x=i==0?1.f:i%67==0?-.3f:0.f;auto y=d.process(x,x);auto z=ref.process(x);double dry=i<lat?0.:i==lat?1.:((i-lat)%67==0?double(-.3f):0.);cmp(y.left,z,z,0.,dry);cmp(y.right,z,z,0.,dry);}
   check(d.submit(320.,6800.));
  }
 }
 // Concurrent publisher stress; deterministic sample comparison above covers exact transitions.
 D d;check(d.prepare(48000));std::atomic<bool> done{false};std::atomic<int> accepted{0};std::thread producer([&]{for(int i=0;i<400;++i){while(!d.submit(150.+(i*17)%651,1500.+(i*43)%6501))std::this_thread::yield();++accepted;}done.store(true,std::memory_order_release);});
 std::size_t frames=0;while(!done.load(std::memory_order_acquire)||frames<50000){
#ifdef SYNTHCAT_TRACK_NEW
 tracking=true;
#endif
 auto y=d.process(.25f,-.5f);
#ifdef SYNTHCAT_TRACK_NEW
 tracking=false;
#endif
 check(std::isfinite(y.left.low)&&std::isfinite(y.right.high));if(frames>=d.latencySamples()){check(std::abs(y.left.low+y.left.mid+y.left.high-.25)<1e-12);check(std::abs(y.right.low+y.right.mid+y.right.high+.5)<1e-12);}++frames;}producer.join();check(accepted==400);
 #ifdef SYNTHCAT_TRACK_NEW
 check(allocations==0);std::cout<<"Audio process tracked new/new[]: "<<allocations<<"\n";
#endif
 std::cout<<std::setprecision(12)<<checks<<" checks, max oracle error "<<worst<<", 400 concurrent bank submissions, "<<frames<<" stress frames\n";
}
