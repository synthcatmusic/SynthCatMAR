#include "Source/DSP/Dynamics/ThreeBandCrossoverMinimumPhase.h"
#include <iostream>
#include <iomanip>
#include <fstream>
#include <random>
#include <cstdlib>
#include <limits>
#include <new>
using C=synthcat::dynamics::ThreeBandCrossoverMinimumPhase;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
static unsigned long long checks=0;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
static bool finite(C::Bands x){return std::isfinite(x.low)&&std::isfinite(x.mid)&&std::isfinite(x.high);}
static bool equal(C::Bands a,C::Bands b){return a.low==b.low&&a.mid==b.mid&&a.high==b.high;}
int main(int argc,char** argv){
 if(argc!=2)return 2;
 std::ofstream out(argv[1],std::ios::binary);check(bool(out));
 #ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
 #endif
 std::mt19937 gen(231);std::uniform_real_distribution<float> u(-1.,1.);
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.}){
  for(double low:{150.,180.,475.,800.})for(double high:{1500.,2500.,4750.,8000.}){
   C a;check(a.prepare(fs,low,high));check(a.latencySamples()==0);
   const unsigned n=static_cast<unsigned>(fs*.1);
   for(unsigned i=0;i<n;++i){auto y=a.process(i==0?1.f:0.f,i==0?1.f:0.f);check(finite(y.left)&&equal(y.left,y.right));const double v[]{y.left.low,y.left.mid,y.left.high};out.write(reinterpret_cast<const char*>(v),sizeof v);}
  }
  C a,b;check(a.prepare(fs)&&b.prepare(fs));check(!a.prepare(0.)&&!a.setTargets(NAN,2500.)&&!a.setTargets(900.,2500.));
  #ifdef SYNTHCAT_TRACK_NEW
  tracking=true;allocations=0;
  #endif
  for(unsigned i=0;i<200000;++i){if(i%173==0){const double lo=150.+650.*(u(gen)+1.)*.5,hi=1500.+6500.*(u(gen)+1.)*.5;check(a.setTargets(lo,hi)&&b.setTargets(lo,hi));}float x=u(gen),z=u(gen);if(i%1097==0)x=std::numeric_limits<float>::quiet_NaN();if(i%1733==0)z=std::numeric_limits<float>::infinity();auto y=a.process(x,z),q=b.process(x,z);check(finite(y.left)&&finite(y.right)&&equal(y.left,q.left)&&equal(y.right,q.right));if(i%12289==0){a.reset();b.reset();}}
  a.reset();for(unsigned i=0;i<10000;++i){auto y=a.process(i==0?std::numeric_limits<float>::max():0.f,i==0?-std::numeric_limits<float>::max():0.f);check(finite(y.left)&&finite(y.right));}
  #ifdef SYNTHCAT_TRACK_NEW
  tracking=false;check(allocations==0);
  #endif
 }
 check(bool(out));std::cout<<checks<<" checks passed; 96 static impulses and 1.2M automated stereo frames\n";
}
