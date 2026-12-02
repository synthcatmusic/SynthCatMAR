#include "DSP/Dynamics/ThreeBandIIRDetectorBank.h"
#include <iostream>
#include <random>
#include <cstdlib>
#include <limits>
using namespace synthcat::dynamics;
using Bank=ThreeBandIIRDetectorBank;
using S=ThreeBandDetectorSources::Source;
using Sources=ThreeBandDetectorSources::Sources;
using Bands=Bank::Bands;
using Sample=Bank::Sample;
static unsigned long long checks=0;
static void check(bool x){++checks;if(!x){std::cerr<<"failure "<<checks<<'\n';std::abort();}}
static Bands split(ThreeBandCrossoverMinimumPhase::Stereo x){return {{{x.left.low,x.right.low},{x.left.mid,x.right.mid},{x.left.high,x.right.high}}};}
static double mag(double x){return std::isfinite(x)?std::min(std::abs(x),1e6):0.;}
int main(){
 std::mt19937 gen(782945);std::uniform_real_distribution<float> sig(-1,1);
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2}){
  Bank bank; Sources target{S::internal,S::pre,S::external};
  check(bank.prepare(fs,nc,180.,2500.,target));check(bank.latencySamples()==0);
  ThreeBandCrossoverMinimumPhase main,pre,ext;check(main.prepare(fs));check(pre.prepare(fs));check(ext.prepare(fs));
  const int N=std::lround(fs*.02);std::array<std::array<long double,3>,3>w{},start{};std::array<int,3> age{};
  for(int k=0;k<3;++k){w[k][k]=1;start[k]=w[k];age[k]=N;}
  for(int i=0;i<60000;++i){
   if(i%257==0){double lo=150+gen()%651,hi=1500+gen()%6501;check(bank.setTargets(lo,hi));check(main.setTargets(lo,hi));check(pre.setTargets(lo,hi));check(ext.setTargets(lo,hi));}
   if(i%199==0){auto t=target;for(int k=0;k<3;++k){t[k]=S(gen()%3);if(t[k]!=target[k]){start[k]=w[k];age[k]=0;}}target=t;bank.setSources(target);}
   if(i%7919==0){bank.reset();main.reset();pre.reset();ext.reset();for(int k=0;k<3;++k){w[k]={};w[k][unsigned(target[k])]=1;start[k]=w[k];age[k]=N;}}
   if(i%887==0)check(!bank.setTargets(0,2500));
   float l=sig(gen),r=sig(gen);if(i%181==0)l=std::numeric_limits<float>::quiet_NaN();
   Sample p{sig(gen),sig(gen),unsigned(gen()%3)},e{sig(gen),sig(gen),unsigned(gen()%3)};
   if(i%61==0)e={0,0,2};
   if(i%167==0)p.left=std::numeric_limits<float>::infinity();
   const auto a=split(main.process(l,nc==1?l:r));
   auto refKey=[&](ThreeBandCrossoverMinimumPhase& c,Sample s){auto b=split(c.process(s.channels?s.left:0.f,s.channels==2?s.right:s.channels?s.left:0.f));if(nc==1)for(auto& v:b)v[0]=v[1]=std::max(std::abs(v[0]),std::abs(v[1]));return b;};
   auto pb=refKey(pre,p),eb=refKey(ext,e);auto f=bank.process(l,r,p,e);
   for(int k=0;k<3;++k){
    if(age[k]<N){long double t=static_cast<long double>(++age[k])/N;for(int j=0;j<3;++j)w[k][j]=start[k][j]*(1-t)+(unsigned(target[k])==unsigned(j)?t:0);}
    for(int c=0;c<2;++c){double local=a[k][nc==1?0:c];check(f.programme[k][c]==local);double expected=w[k][0]*mag(local)+w[k][1]*(p.channels?mag(pb[k][c]):mag(local))+w[k][2]*(e.channels?mag(eb[k][c]):mag(local));check(std::abs(mag(f.detector[k][c])-expected)<1e-10);if(w[k][0]==1)check(f.detector[k][c]==local);}
   }
  }
  // Prefix delay: history captures chunks; keys read at programme's delayed time.
  synthcat::dsp::SidechainHistory h;check(h.prepare(79,127));check(bank.prepare(fs,nc,180,2500,{S::external,S::external,S::external}));
  check(main.prepare(fs));std::array<float,127> input{};std::array<float,4096> timeline{};
  for(auto& v:timeline)v=sig(gen);
  for(int offset=0;offset<4096;){int n=std::min(127,4096-offset);for(int i=0;i<n;++i)input[i]=timeline[offset+i];check(h.capture({input.data(),nullptr},{input.data(),nullptr},n));
   for(int i=0;i<n;++i){int t=offset+i;float aligned=t>=79?timeline[t-79]:0;auto f=bank.process(aligned,aligned,{},h.read(synthcat::dsp::SidechainHistory::Source::external,79,i));auto ref=split(main.process(aligned,aligned));for(int k=0;k<3;++k)for(int c=0;c<2;++c){check(f.programme[k][c]==ref[k][c]);check(mag(f.detector[k][c])==mag(ref[k][c]));}}
   offset+=n;
  }
 }
 std::cout<<checks<<" checks passed\n";
}
