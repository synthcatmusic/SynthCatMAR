#include "DSP/Dynamics/ThreeBandFIRDetectorBank.h"
#include <cstdlib>
#include <iostream>
#include <random>
#include <limits>
using namespace synthcat::dynamics;
using Bank=ThreeBandFIRDetectorBank;
using Src=ThreeBandDetectorSources::Source;
using Sample=Bank::Sample;
static long checks=0;
void check(bool v){++checks;if(!v){std::cerr<<"failure at "<<checks<<'\n';std::abort();}}
Bank::Bands split(Bank::Filter::Frame x){return {{{x.left.low,x.right.low},{x.left.mid,x.right.mid},{x.left.high,x.right.high}}};}
double finite(float x){return std::isfinite(x)?x:0.;}
int main(){
 std::mt19937 gen(913);std::uniform_real_distribution<float> d(-1,1);
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2}){
  const std::size_t p=nc==1?128:512;
  Bank bank;check(bank.prepare(fs,nc,180.,2500.,p,{Src::internal,Src::pre,Src::external}));
  Bank::Filter original,pre,ext;check(original.prepare(fs,180.,2500.,p));check(pre.prepare(fs,180.,2500.,p));check(ext.prepare(fs,180.,2500.,p));
  auto latency=static_cast<std::size_t>(std::llround(fs*.02))+p;auto support=2*static_cast<std::size_t>(std::llround(fs*.02))+p+1;
  check(bank.latencySamples()==latency);check(bank.warmupSamples()==support);check(!bank.prepare(fs,3));check(bank.latencySamples()==latency);
  std::vector<float> lhist,rhist;std::size_t pr=0,er=0;unsigned pw=0,ew=0;
  for(std::size_t i=0;i<3*support+1000;++i){
   if(i==2*support+333){bank.reset();original.reset();pre.reset();ext.reset();lhist.clear();rhist.clear();pr=er=0;pw=ew=0;}
   float l=d(gen),r=d(gen);if(i%977==0)l=std::numeric_limits<float>::quiet_NaN();
   Sample a{d(gen),d(gen),2},b{d(gen),d(gen),1};
   if(i>=support+17&&i<support+29)a.channels=0;
   if(i>=support+51&&i<support+102)b.channels=2;
   if(i>=support+110&&i<support+120)b.channels=0;
   if(i>=support&&i<support+17)b.left=0.f;
   const auto update=[&](Sample s,std::size_t& run,unsigned& width){if(!s.channels){run=0;width=0;}else{if(width!=s.channels)run=0;width=s.channels;++run;}return run>=support;};
   bool ap=update(a,pr,pw),bp=update(b,er,ew);
   auto x=bank.process(l,r,a,b);
   auto ref=split(original.process(l,nc==1?l:r));auto pa=split(pre.process(a.channels?a.left:0.f,a.channels?(a.channels==1?a.left:a.right):0.f));auto pb=split(ext.process(b.channels?b.left:0.f,b.channels?(b.channels==1?b.left:b.right):0.f));
   if(nc==1)for(std::size_t k=0;k<3;++k){ref[k][1]=ref[k][0];pa[k][0]=pa[k][1]=std::max(std::abs(pa[k][0]),std::abs(pa[k][1]));pb[k][0]=pb[k][1]=std::max(std::abs(pb[k][0]),std::abs(pb[k][1]));}
   check(x.preReady==ap);check(x.externalReady==bp);
   for(int k=0;k<3;++k)for(int c=0;c<2;++c){check(x.programme[k][c]==ref[k][c]);double want=k==0?ref[k][c]:std::abs(k==1&&ap?pa[k][c]:k==2&&bp?pb[k][c]:ref[k][c]);check(x.detector[k][c]==want);}
   lhist.push_back(static_cast<float>(finite(l)));rhist.push_back(static_cast<float>(finite(nc==1?l:r)));
   for(int c=0;c<2;++c){const auto& hist=c? rhist:lhist;double expected=hist.size()>latency?hist[hist.size()-1-latency]:0.;check(std::abs(x.programme[0][c]+x.programme[1][c]+x.programme[2][c]-expected)<1e-12);}
  }
 }
 // Direct time-domain convolution reference, independent of partitioned FFT,
 // with exact group-delay alignment at the plugin's fixed 256 partition.
 {
  Bank b;check(b.prepare(48000.,2,180.,2500.,256,{Src::external,Src::external,Src::external}));
  ThreeBandCrossoverReference refs[2];for(auto& ref:refs)check(ref.prepare(48000.,180.,2500.));
  std::vector<Bank::Bands> history;
  for(std::size_t i=0;i<8000;++i){float l=d(gen),r=d(gen);auto a=refs[0].process(l),z=refs[1].process(r);history.push_back({{{a.low,z.low},{a.mid,z.mid},{a.high,z.high}}});auto x=b.process(0,0,{},Sample{l,r,2});for(int k=0;k<3;++k)for(int c=0;c<2;++c){check(x.programme[k][c]==0.);if(x.externalReady)check(std::abs(x.detector[k][c]-std::abs(history[i-256][k][c]))<1e-10);}}
 }
 std::cout<<checks<<" checks passed\n";
}
