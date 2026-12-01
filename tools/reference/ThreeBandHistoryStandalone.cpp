#include "Source/DSP/Dynamics/ThreeBandRoutingCore.h"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
using namespace synthcat::dynamics;
using H=ThreeBandHistory;
static unsigned long long checks=0;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
static bool equal(const H::Band& a,const H::Band& b){return a.inputPeak==b.inputPeak&&a.outputPeak==b.outputPeak&&a.minGain==b.minGain;}
static bool bits(float a,float b){return std::memcmp(&a,&b,sizeof a)==0;}
static void push(H& h,float v){const std::array<double,3> a{v,2.*v,3.*v},r{-v/2.,v,-2.*v},g{.5,2.,0.},gain{.25,.5,1.};h.push(a,r,g,g,gain);}
int main(){
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.}){
  H h;H::Latest l;H::Snapshot s;h.prepare(fs);check(!h.readLatest(l)&&!h.read(s));
  const unsigned n=unsigned(std::llround(fs*.01));
  for(unsigned i=0;i<520;++i){float v=float(i+1)/1024.f;for(unsigned j=0;j<n;++j){push(h,v*float(j+1)/float(n));if(j+1<n&&i==0)check(!h.readLatest(l));}check(h.readLatest(l));check(l.end==i+1&&l.secondsPerBin==double(n)/fs);check(equal(l.bin[0],{v,v*.5f,.25f}));check(equal(l.bin[1],{v*2,v*4,.5f}));check(equal(l.bin[2],{v*3,0,1}));}
  check(h.read(s)&&s.count==512&&s.end==520);check(s.bins[0][0].inputPeak==9.f/1024.f);check(equal(s.bins[511][0],l.bin[0]));
  push(h,999.f);h.reset();check(!h.readLatest(l)&&!h.read(s));for(unsigned j=0;j<n;++j)push(h,.125f);check(h.readLatest(l)&&l.end==521&&l.bin[0].inputPeak==.125f);h.prepare(NAN);push(h,1.f);check(!h.readLatest(l));
  for(auto mode:{ThreeBandRoutingCore::Mode::minimumPhase,ThreeBandRoutingCore::Mode::linearPhase})for(int nc:{1,2}){
   ThreeBandRoutingCore a,b;ThreeBandMixSettings mix;mix.bands[0].makeupDb=6.;mix.bands[1].mute=true;std::array<ThreeBandSettings,3> dyn{};
   check(a.prepare(fs,nc,mode,180.,2500.,256,dyn,mix)&&b.prepare(fs,nc,mode,180.,2500.,256,dyn,mix));h.prepare(fs);
   H::Snapshot snap;for(unsigned j=0;j<5*n+unsigned(a.latencySamples());++j){float x=float(.5*std::sin(j*.025)),y=float(.4*std::cos(j*.37));auto u=a.process(x,y,&h),v=b.process(x,y);check(bits(u.left,v.left)&&bits(u.right,v.right));}
   check(h.read(snap)&&snap.count>=5);for(unsigned j=0;j<snap.count;++j){auto bin=snap.bins[j];check(bin[1].outputPeak==0.f);for(auto band:bin)check(band.minGain==1.f);check(std::abs(bin[0].outputPeak-bin[0].inputPeak*float(std::pow(10.,6./20.)))<2e-6f);}
  }
 }
 H h;h.prepare(44100.);std::atomic<bool> done{false},valid{true};std::atomic<unsigned> reads{0};
 auto vFor=[](std::uint64_t end){return float(end%997+1)/1024.f;};
 auto verify=[&](const H::Bin& b,std::uint64_t end){const float v=vFor(end);return equal(b[0],{v,v*.5f,.25f})&&equal(b[1],{v*2,v*4,.5f})&&equal(b[2],{v*3,0.f,1.f});};
 auto reader=[&]{H::Snapshot s;H::Latest l;while(!done.load()){if(h.read(s)){for(unsigned i=0;i<s.count;++i)if(!verify(s.bins[i],s.end-s.count+i+1))valid.store(false);++reads;}if(h.readLatest(l)&&!verify(l.bin,l.end))valid.store(false);}};
 std::thread a(reader),b(reader);for(unsigned j=0;j<1300;++j){if(j%37==0)h.prepare(j%2?48000.:44100.);const unsigned n=(j/37)%2?480u:441u;for(unsigned i=0;i<n;++i)push(h,vFor(j+1));}done.store(true);a.join();b.join();check(valid.load()&&reads.load()>0);std::cout<<checks<<" checks passed; concurrent successful snapshots "<<reads.load()<<'\n';
}
