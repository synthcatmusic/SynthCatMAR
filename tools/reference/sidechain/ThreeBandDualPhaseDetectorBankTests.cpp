#include "DSP/Dynamics/ThreeBandDualPhaseDetectorBank.h"
#include <iostream>
#include <random>
#include <cstdlib>
#include <limits>
using namespace synthcat::dynamics;
using Bank=ThreeBandDualPhaseDetectorBank;
using Sample=Bank::Sample;
using Mode=Bank::Mode;
using Selector=Bank::Selector;
std::size_t checks=0;
void check(bool b){++checks;if(!b){std::cerr<<"failed check "<<checks<<'\n';std::abort();}}
void equal(const Selector::Bands& a,const Selector::Bands& b){for(unsigned k=0;k<3;++k)for(unsigned c=0;c<2;++c)check(a[k][c]==b[k][c]);}
struct Input{float l=0,r=0;Sample p{},e{};};
int main(){
 std::mt19937 rng(48134);std::uniform_real_distribution<float> sig(-1,1);
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2}){
  const std::size_t part=nc==1?128:256;Bank d;ThreeBandIIRDetectorBank iir;ThreeBandFIRDetectorBank fir;
  Selector::Sources sources{Selector::Source::internal,Selector::Source::pre,Selector::Source::external};
  check(d.prepare(fs,nc,Mode::minimumPhase,220.,3100.,part,sources));check(iir.prepare(fs,nc,220.,3100.,sources));check(fir.prepare(fs,nc,180.,2500.,part,sources));
  const auto D=std::size_t(std::llround(fs*.02))+part;check(d.latencySamples()==D);check(!d.prepare(fs,3,Mode::linearPhase));check(d.latencySamples()==D);
  std::vector<Input> timeline;timeline.reserve(24000);Mode target=Mode::minimumPhase;long double weight=0,start=0;unsigned age=0,N=std::llround(fs*.005);unsigned active=0;
  for(unsigned n=0;n<24000;++n){
   if(n==12000){d.reset();iir.reset();fir.reset();timeline.clear();weight=target==Mode::linearPhase?1:0;active=0;check(!d.transitioning());}
   if(n%317==0){auto mode=(rng()%2)?Mode::linearPhase:Mode::minimumPhase;d.request(mode);if(mode!=target){target=mode;start=weight;age=0;active=N;}}
   if(n%701==0){for(auto& s:sources)s=static_cast<Selector::Source>(rng()%3);d.setSources(sources);iir.setSources(sources);fir.setSources(sources);}
   if(n%503==0){double lo=150+rng()%651,hi=1500+rng()%6501;check(d.setIIRCutoffs(lo,hi));check(iir.setTargets(lo,hi));}
   if(active){++age;--active;weight=start+(static_cast<long double>(target==Mode::linearPhase)-start)*age/N;}
   Input x{sig(rng),sig(rng),{sig(rng),sig(rng),unsigned(rng()%3)},{sig(rng),sig(rng),unsigned(rng()%3)}};
   // Long valid windows interleaved with random gaps, including silent keys.
   if(n%10000<8500){x.p.channels=2;x.e.channels=1;}if(n%101==0)x.l=std::numeric_limits<float>::quiet_NaN();if(n%107==0)x.r=0;
   x.l=std::isfinite(x.l)?x.l:0.f;x.r=nc==1?x.l:x.r;timeline.push_back(x);
   Input delayed=timeline.size()>D?timeline[timeline.size()-1-D]:Input{};
   auto a=d.process(x.l,x.r,x.p,x.e);auto b=iir.process(delayed.l,delayed.r,delayed.p,delayed.e);auto c=fir.process(x.l,x.r,x.p,x.e);
   equal(a.iir.programme,b.programme);equal(a.iir.detector,b.detector);equal(a.fir.programme,c.programme);equal(a.fir.detector,c.detector);
   check(a.fir.preReady==c.preReady);check(a.fir.externalReady==c.externalReady);check(std::abs(a.linearWeight-double(weight))<1e-12);check(d.transitioning()==(active!=0));
  }
  // Neither key may enter silent programme, even after a reset and switching modes.
  d.reset();d.setSources({Selector::Source::external,Selector::Source::external,Selector::Source::external});
  for(std::size_t n=0;n<2*D+1024;++n){if(n==D)d.request(Mode::linearPhase);auto a=d.process(0,0,{1,1,2},{1,-1,2});equal(a.iir.programme,{});equal(a.fir.programme,{});}
 }
 std::cout<<checks<<" checks passed\n";
}
