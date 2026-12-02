#include "Source/DSP/Dynamics/ThreeBandDualPhaseCore.h"
#include <chrono>
#include <iostream>
#include <random>
#include <iomanip>
#include <cstdlib>
using namespace synthcat::dynamics;
using R=ThreeBandRoutingCore;using D=ThreeBandDualPhaseCore;using S=ThreeBandDetectorSources::Source;
static unsigned long long checks=0;
void check(bool v){++checks;if(!v){std::cerr<<"failed at "<<checks<<'\n';std::abort();}}
std::array<ThreeBandSettings,3> settings(){std::array<ThreeBandSettings,3>s{};for(auto& b:s){b.dynamics={-24.,4.,0.,1.,30.};b.mode=DetectorMode::Peak;b.link=.7;}return s;}
void compare(const ThreeBandHistory& a,const ThreeBandHistory& b){ThreeBandHistory::Snapshot x,y;check(a.read(x)==b.read(y));check(x.count==y.count);check(x.end==y.end);check(x.secondsPerBin==y.secondsPerBin);for(unsigned i=0;i<x.count;++i)for(unsigned k=0;k<3;++k){check(x.bins[i][k].inputPeak==y.bins[i][k].inputPeak);check(x.bins[i][k].outputPeak==y.bins[i][k].outputPeak);check(x.bins[i][k].minGain==y.bins[i][k].minGain);}}
int main(int argc,char**){
 std::mt19937 rng(4711);std::uniform_real_distribution<float> rand(-.5f,.5f);
 if(argc==1){for(double fs:{44100.,48000.,96000.,192000.})for(int nc:{1,2}){
  for(auto mode:{R::Mode::minimumPhase,R::Mode::linearPhase}){R a,b;ThreeBandHistory ha,hb;ha.prepare(fs);hb.prepare(fs);check(a.prepare(fs,nc,mode,180,2500,256,settings()));check(b.prepare(fs,nc,mode,180,2500,256,settings(),{},false,true));
   for(int i=0;i<24000;++i){float l=rand(rng),r=nc==1?l:rand(rng);R::Keys key{{rand(rng),rand(rng),2},{rand(rng),rand(rng),2}};auto x=a.process(l,r,&ha),y=b.processWithKeys(l,r,key,&hb);check(x.left==y.left&&x.right==y.right);if(i==12000){a.reset();b.reset();ha.reset();hb.reset();}}
   compare(ha,hb);
  }
  D a,b;ThreeBandHistory ha,hb;ha.prepare(fs);hb.prepare(fs);check(a.prepare(fs,nc,R::Mode::minimumPhase,180,2500,256,settings()));check(b.prepare(fs,nc,R::Mode::minimumPhase,180,2500,256,settings(),{},false,5.,true));
  for(int i=0;i<24000;++i){auto mode=(i/1000)%2?R::Mode::minimumPhase:R::Mode::linearPhase;a.request(mode);b.request(mode);float l=rand(rng),r=nc==1?l:rand(rng);R::Keys key{{rand(rng),rand(rng),2},{rand(rng),rand(rng),2}};auto *ai=mode==R::Mode::minimumPhase?&ha:nullptr,*af=ai?nullptr:&ha,*bi=ai?&hb:nullptr,*bf=ai?nullptr:&hb;auto x=a.process(l,r,ai,af),y=b.processWithKeys(l,r,key,bi,bf);check(x.left==y.left&&x.right==y.right);}compare(ha,hb);
 }std::cout<<checks<<" checks, actual telemetry and audio match legacy Internal\n";return 0;}
 // Isolated core benchmark, single-thread, 256-frame simulated callbacks, no JUCE.
 constexpr int frames=256,blocks=450;std::array<float,frames> l{},r{},p{},e{};for(int i=0;i<frames;++i){l[i]=rand(rng);r[i]=rand(rng);p[i]=rand(rng);e[i]=rand(rng);}
 volatile double checksum=0;std::cout<<"rate,mode,sidechain,median_ns_frame,p99_us_block,max_us_block\n";
 for(double fs:{48000.,96000.,192000.})for(int mode=0;mode<3;++mode)for(bool enable:{false,true}){
  R fixed;D dual;ThreeBandHistory h;h.prepare(fs);auto src=R::Sources{S::external,S::pre,S::internal};
  if(mode==2)check(dual.prepare(fs,2,R::Mode::minimumPhase,180,2500,256,settings(),{},false,5.,enable,src));else check(fixed.prepare(fs,2,mode==0?R::Mode::minimumPhase:R::Mode::linearPhase,180,2500,256,settings(),{},false,enable,src));
  std::vector<double> times;times.reserve(blocks);for(int b=-40;b<blocks;++b){auto t=std::chrono::steady_clock::now();for(int i=0;i<frames;++i){R::Keys key{{p[i],p[i],1},{e[i],-e[i],2}};auto x=mode==2?dual.processWithKeys(l[i],r[i],key,&h):fixed.processWithKeys(l[i],r[i],key,&h);checksum+=x.left;}auto elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count();if(b>=0)times.push_back(elapsed);}
  std::sort(times.begin(),times.end());std::cout<<fs<<','<<mode<<','<<enable<<','<<std::fixed<<std::setprecision(2)<<times[times.size()/2]*1000/frames<<','<<times[times.size()*99/100]<<','<<times.back()<<'\n';
 }std::cerr<<"checksum="<<checksum<<'\n';
}
