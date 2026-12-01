#include "Source/DSP/Dynamics/ThreeBandTimeVaryingFIR.h"
#include <cstdlib>
#include <iostream>
#include <iomanip>
#include <random>
#include <limits>
#include <new>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
[[gnu::noinline]] void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
[[gnu::noinline]] void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
namespace {
unsigned long long checks=0,oracleCount=0;double worst=0.,reconstruction=0.,rampError=0.;
void check(bool yes){++checks;if(!yes){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
struct Ramp {double from,target;unsigned age=0,length;double value()const{return age>=length?target:from+(target-from)*double(age)/length;}void set(double x){if(x!=target){from=value();target=x;age=0;}}double tick(){if(age<length)++age;return value();}};
double finite(float x){return std::isfinite(x)?x:0.;}
using Frame=ThreeBandTimeVaryingFIR::Stereo;
std::array<double,6> flatten(Frame a){return {a.left.low,a.left.mid,a.left.high,a.right.low,a.right.mid,a.right.high};}
// Exact, directly designed independent per-output reference. Uses the existing fixed-filter
// design, then a direct convolution over the full history with no interpolated anchors.
Frame exact(double fs,double lo,double hi,const std::vector<float>& l,const std::vector<float>& r,std::size_t i,std::size_t m){
 ThreeBandCrossoverReference ref;check(ref.prepare(fs,lo,hi));auto calc=[&](const std::vector<float>& x){double a=0.,b=0.;for(std::size_t k=0;k<=2*m&&k<=i;++k){auto j=std::min(k,2*m-k);a+=ref.lowerHalf()[j]*finite(x[i-k]);b+=ref.upperHalf()[j]*finite(x[i-k]);}double dry=i>=m?finite(x[i-m]):0.;return ThreeBandTimeVaryingFIR::Bands{a,b-a,dry-b};};return {calc(l),calc(r)};
}
void run(double fs,unsigned spacing){
 ThreeBandTimeVaryingFIR a,b;check(a.prepare(fs,150,1500,spacing)&&b.prepare(fs,150,1500,spacing));auto m=a.latencySamples();check(m==std::size_t(std::llround(fs*.02)));check(!a.prepare(fs,150,1500,20)&&a.latencySamples()==m);check(!a.setTargets(NAN,2500));
 const auto n=5*m+73;std::vector<float> l(n),r(n);std::vector<Frame> out(n);std::mt19937 rng(12);std::uniform_real_distribution<float> u(-.7f,.7f);for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng);}l[5]=NAN;r[7]=INFINITY;
 // A full sweep, repeated requests, mid-ramp reversal, fractional target and exact endpoint.
 const std::array<std::size_t,5> times{0,m,m+m/3,2*m+17,3*m+17};
 const std::array<std::array<double,2>,5> targets{{{800,8000},{800,8000},{150,1500},{437.125,6342.625},{180,2500}}};
 auto event=[&](std::size_t i){return std::size_t(std::upper_bound(times.begin(),times.end(),i)-times.begin()-1);};
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=true;allocations=0;
 #endif
 for(std::size_t i=0;i<n;){auto e=event(i);check(b.setTargets(targets[e][0],targets[e][1]));check(!b.processBlock(nullptr,r.data()+i,out.data()+i,1));auto end=e+1<times.size()?times[e+1]:n;auto count=std::min({n-i,end-i,std::size_t(1+rng()%2048)});check(b.processBlock(l.data()+i,r.data()+i,out.data()+i,count));i+=count;}
 Ramp lo{150,150,0,unsigned(m)},hi{1500,1500,0,unsigned(m)};
 for(std::size_t i=0;i<n;++i){auto e=event(i);check(a.setTargets(targets[e][0],targets[e][1]));lo.set(targets[e][0]);hi.set(targets[e][1]);const auto y=a.process(l[i],r[i]);const auto q=a.currentCutoffs();const double expectedLo=lo.tick(),expectedHi=hi.tick();const double re=std::max(std::abs(q.low-expectedLo),std::abs(q.high-expectedHi));rampError=std::max(rampError,re);check(re<2e-8);check(flatten(y)==flatten(out[i]));const double dl=i<m?0:finite(l[i-m]),dr=i<m?0:finite(r[i-m]);const double err=std::max(std::abs(y.left.low+y.left.mid+y.left.high-dl),std::abs(y.right.low+y.right.mid+y.right.high-dr));reconstruction=std::max(reconstruction,err);check(err<2e-14);for(auto v:flatten(y))check(std::isfinite(v));
  if(i%97==0||i==m-1||i==n-1){
  #ifdef SYNTHCAT_TRACK_NEW
  tracking=false;
  #endif
  auto ref=flatten(exact(fs,q.low,q.high,l,r,i,m)),v=flatten(y);for(unsigned j=0;j<6;++j){auto error=std::abs(v[j]-ref[j]);worst=std::max(worst,error);++oracleCount;check(error<(spacing==5?0.00005:0.0008));}
  #ifdef SYNTHCAT_TRACK_NEW
  tracking=true;
  #endif
  }
 }
 auto q=a.currentCutoffs();check(q.low==180&&q.high==2500);check(a.setTargets(800,8000));a.process(1,1);a.reset();q=a.currentCutoffs();check(q.low==800&&q.high==8000);for(std::size_t i=0;i<m+3;++i){auto y=a.process(0,0);check(flatten(y)==std::array<double,6>{});}
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=false;check(allocations==0);
 #endif
 std::cout<<"fs="<<fs<<" spacing="<<spacing<<" bytes="<<a.bankBytes()<<'\n';
}
}
int main(){
 #ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto p=f(8);tracking=false;::operator delete(p);check(allocations==1);
 #endif
 ThreeBandTimeVaryingFIR empty;check(!empty.setTargets(180,2500)&&empty.latencySamples()==0&&!empty.processBlock(nullptr,nullptr,nullptr,0));
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned s:{5u,10u})run(fs,s);
 std::cout<<std::setprecision(12)<<checks<<" checks, "<<oracleCount<<" direct oracle band samples, max sample error "<<worst<<", reconstruction "<<reconstruction<<", ramp Hz error "<<rampError<<'\n';
}
