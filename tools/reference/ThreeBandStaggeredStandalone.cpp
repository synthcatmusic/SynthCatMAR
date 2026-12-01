#include "Source/DSP/Dynamics/ThreeBandCrossoverStaggered.h"
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <new>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
namespace {
unsigned long long checks=0;double worst=0.,reconstruction=0.,stereo=0.;
void check(bool yes){++checks;if(!yes){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
using B=ThreeBandCrossoverReference::Bands;
double err(B a,B b){return std::max({std::abs(a.low-b.low),std::abs(a.mid-b.mid),std::abs(a.high-b.high)});}
void compare(B a,B b){double e=err(a,b);worst=std::max(worst,e);check(e<2e-12);}
float finite(float f){return std::isfinite(f)?f:0.f;}
void run(double fs,std::size_t p){
 ThreeBandCrossoverStaggered a,b,mono;ThreeBandCrossoverDistributed8 l,r;
 const ThreeBandCrossoverStaggered::Anchor x{150.,1500.},y{800.,8000.};
 check(a.prepare(fs,x,y,p,.3,.7)&&b.prepare(fs,x,y,p,.3,.7)&&mono.prepare(fs,x,y,p,.3,.7)&&l.prepare(fs,x,y,p,.3,.7)&&r.prepare(fs,x,y,p,.3,.7));
 const auto d=a.latencySamples();check(d==static_cast<std::size_t>(std::llround(fs*.02))+p);check(!a.prepare(fs,x,y,64)&&a.latencySamples()==d);
 const std::size_t n=3*d+8192,step=static_cast<std::size_t>(std::llround(fs*.02))/3+7;
 std::vector<float> L(n),R(n);std::vector<ThreeBandCrossoverStaggered::Frame> out(n);
 std::mt19937 rng(481);std::uniform_real_distribution<float> u(-.9f,.9f);
 for(std::size_t i=0;i<n;++i){L[i]=u(rng);R[i]=u(rng)*.7f;}
 L[3]=NAN;R[5]=INFINITY;L[9]=-0.f;
 auto targets=[&](std::size_t i){double t=double((i/step)%9)/8.;return std::array<double,2>{t,1.-t};};
#ifdef SYNTHCAT_TRACK_NEW
 tracking=true;allocations=0;
#endif
 for(std::size_t i=0;i<n;){auto t=targets(i);check(b.setTargets(t[0],t[1]));check(!b.setTargets(NAN,0.)&&!b.processBlock(nullptr,R.data()+i,out.data()+i,1));const auto k=std::min({n-i,step-i%step,std::size_t(1+rng()%2048)});check(b.processBlock(L.data()+i,R.data()+i,out.data()+i,k));i+=k;}
 for(std::size_t i=0;i<n;++i){auto t=targets(i);check(a.setTargets(t[0],t[1])&&l.setTargets(t[0],t[1])&&r.setTargets(t[0],t[1])&&mono.setTargets(t[0],t[1]));const auto v=a.process(L[i],R[i]),m=mono.process(L[i],L[i]);compare(v.left,l.process(L[i]));compare(v.right,r.process(R[i]));check(err(v.left,out[i].left)==0.&&err(v.right,out[i].right)==0.);const auto e=err(m.left,m.right);stereo=std::max(stereo,e);check(e<2e-12);const double dl=i<d?0.:finite(L[i-d]),dr=i<d?0.:finite(R[i-d]);const auto re=std::max(std::abs(v.left.low+v.left.mid+v.left.high-dl),std::abs(v.right.low+v.right.mid+v.right.high-dr));reconstruction=std::max(reconstruction,re);check(re<2e-12);}
 a.reset();l.reset();r.reset();for(std::size_t i=0;i<2*d+1;++i){auto v=a.process(i==0?1.f:0.f,i==0?1.f:0.f);compare(v.left,l.process(i==0?1.f:0.f));compare(v.right,r.process(i==0?1.f:0.f));check(std::abs(v.left.low+v.left.mid+v.left.high-(i==d?1.:0.))<2e-12&&std::abs(v.right.low+v.right.mid+v.right.high-(i==d?1.:0.))<2e-12);}
#ifdef SYNTHCAT_TRACK_NEW
 tracking=false;check(allocations==0);
#endif
}
}
int main(){
#ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
#endif
 ThreeBandCrossoverStaggered e;check(!e.setTargets(0.,0.)&&!e.processBlock(nullptr,nullptr,nullptr,0));e.reset();
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u})run(fs,p);
 std::cout<<std::setprecision(12)<<checks<<" checks passed; max baseline error "<<worst<<"; max L/R error "<<stereo<<"; reconstruction "<<reconstruction<<'\n';
}
