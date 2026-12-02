#include "Source/DSP/Dynamics/ThreeBandDualPhaseCore.h"
#include <cassert>
#include <iostream>
#include <random>
#include <cstdlib>
#include <new>
using namespace synthcat::dynamics;
using R=ThreeBandRoutingCore; using D=ThreeBandDualPhaseCore;
using S=ThreeBandDetectorSources::Source;
static unsigned long long checks=0,allocs=0;
static bool tracking=false;
void* operator new(std::size_t n){if(tracking)++allocs;if(auto p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{std::free(p);}void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
void check(bool x){++checks;if(!x){std::cerr<<"failed at "<<checks<<'\n';std::abort();}}
std::array<ThreeBandSettings,3> settings(){std::array<ThreeBandSettings,3>s{};for(auto& b:s){b.dynamics={-24.,4.,0.,1.,30.};b.mode=DetectorMode::Peak;b.link=.7;}return s;}
R::Keys key(float p,float e){return {{p,p,1},{e,-e,2}};}
int main(){
 std::mt19937 rng(1701);std::uniform_real_distribution<float> sig(-.9f,.9f);
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2}){
  const auto st=settings();
  for(auto mode:{R::Mode::minimumPhase,R::Mode::linearPhase}){
   R old,now;check(old.prepare(fs,nc,mode,180,2500,256,st));check(now.prepare(fs,nc,mode,180,2500,256,st,{},false,true));check(old.latencySamples()==now.latencySamples());
   for(int i=0;i<14000;++i){
    if(mode==R::Mode::minimumPhase&&i%337==0){const double lo=150+rng()%651,hi=1500+rng()%6501;check(old.setIIRCutoffs(lo,hi));check(now.setIIRCutoffs(lo,hi));}
    if(i%541==0){auto mix=ThreeBandMixSettings{};mix.mix=(rng()%101)/100.;mix.bands[1].makeupDb=double(rng()%13)-6.;old.setMixTargets(mix);now.setMixTargets(mix);}
    if(i==5000){old.reset();now.reset();}
    const float l=sig(rng),r=nc==1?l:sig(rng);const auto k=key(sig(rng),sig(rng));
    tracking=true;auto a=old.process(l,r),b=now.processWithKeys(l,r,k);tracking=false;
    check(a.left==b.left);check(a.right==b.right);
   }
  }
  D old,now;check(old.prepare(fs,nc,R::Mode::minimumPhase,180,2500,256,st));check(now.prepare(fs,nc,R::Mode::minimumPhase,180,2500,256,st,{},false,5.,true));check(old.latencySamples()==now.latencySamples());
  for(int i=0;i<14000;++i){
   if(i%337==0){auto m=(i/337)%2?R::Mode::linearPhase:R::Mode::minimumPhase;old.request(m);now.request(m);const double lo=150+rng()%651,hi=1500+rng()%6501;check(old.setIIRCutoffs(lo,hi));check(now.setIIRCutoffs(lo,hi));}
   const float l=sig(rng),r=nc==1?l:sig(rng);const auto k=key(sig(rng),sig(rng));
   tracking=true;auto a=old.process(l,r),b=now.processWithKeys(l,r,k);tracking=false;
   check(a.left==b.left);check(a.right==b.right);check(old.linearWeight()==now.linearWeight());
  }
  // Fully rendered Dual Phase: compare against two independently driven routing cores.
  D actual;R iir,fir;const R::Sources sources{S::external,S::pre,S::internal};
  check(actual.prepare(fs,nc,R::Mode::linearPhase,180,2500,256,st,{},false,5.,true,sources));
  check(iir.prepare(fs,nc,R::Mode::minimumPhase,180,2500,256,st,{},false,true,sources));
  check(fir.prepare(fs,nc,R::Mode::linearPhase,180,2500,256,st,{},false,true,sources));
  struct Item {float l=0,r=0;R::Keys keys{};};std::vector<Item> delay(actual.latencySamples()+1);std::size_t pos=0;
  for(int i=0;i<14000;++i){
   if(i%347==0){actual.request((i/347)%2?R::Mode::minimumPhase:R::Mode::linearPhase);}
   if(i%541==0){R::Sources src{static_cast<S>(rng()%3),static_cast<S>(rng()%3),static_cast<S>(rng()%3)};actual.setSources(src);iir.setSources(src);fir.setSources(src);}
   float l=sig(rng),r=nc==1?l:sig(rng);auto k=key(sig(rng),sig(rng));if(i%173==0)k.external={};
   delay[pos]={l,r,k};if(++pos==delay.size())pos=0;const auto d=delay[pos];
   tracking=true;auto x=actual.processWithKeys(l,r,k),a=iir.processWithKeys(d.l,d.r,d.keys),b=fir.processWithKeys(l,r,k);tracking=false;
   const auto w=actual.linearWeight();auto blend=[w](float a,float b){return w==0.?a:w==1.?b:a==b?a:static_cast<float>((1.-w)*double(a)+w*double(b));};
   check(x.left==blend(a.left,b.left));check(x.right==blend(a.right,b.right));check(std::isfinite(x.left)&&std::isfinite(x.right));
  }
  // External key may attenuate but cannot leak into zero programme.
  D silence;check(silence.prepare(fs,nc,R::Mode::minimumPhase,180,2500,256,st,{},false,5.,true,{S::external,S::external,S::external}));
  for(int i=0;i<10000;++i){if(i==5000)silence.request(R::Mode::linearPhase);auto y=silence.processWithKeys(0,0,key(1,1));check(y.left==0&&y.right==0);}
  // Invalid calls must not consume key provider or mutate samples.
  float v[3]{1,2,3};float* p[]{v,v};int reads=0;
  check(!actual.processBlockWithKeys(p,3,3,[&](int){++reads;return R::Keys{};}));check(reads==0&&v[0]==1);
 }
 // Verify actual external attenuation on a low-band-only IIR path; silent valid key releases.
 R a,b;ThreeBandMixSettings mix;mix.bands[0].solo=true;
 check(a.prepare(48000,1,R::Mode::minimumPhase,180,2500,256,settings(),mix,false,true,{S::external,S::internal,S::internal}));
 check(b.prepare(48000,1,R::Mode::minimumPhase,180,2500,256,settings(),mix,false,true));
 double ea=0,eb=0;for(int i=0;i<48000;++i){float p=.025f*std::sin(2*3.141592653589793*70*i/48000),k=.8f*std::sin(2*3.141592653589793*70*i/48000);auto x=a.processWithKeys(p,p,key(0,k)),y=b.process(p,p);if(i>24000){ea+=x.left*x.left;eb+=y.left*y.left;}}
 check(ea<eb*.2);check(allocs==0);std::cout<<checks<<" checks, "<<allocs<<" tracked C++ allocations, external/internal power="<<ea/eb<<"\n";
}
