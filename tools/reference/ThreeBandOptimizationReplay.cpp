#include "Source/DSP/Dynamics/ThreeBandRoutingCore.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
using namespace synthcat::dynamics;
static void hash(std::uint64_t& h,float v){std::uint32_t x;std::memcpy(&x,&v,sizeof x);h^=x;h*=1099511628211ULL;}
int main(){
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(auto mode:{ThreeBandRoutingCore::Mode::minimumPhase,ThreeBandRoutingCore::Mode::linearPhase})for(int nc:{1,2}){
  ThreeBandRoutingCore c;ThreeBandHistory h;h.prepare(fs);std::array<ThreeBandSettings,3> dyn{};ThreeBandMixSettings mix;
  if(!c.prepare(fs,nc,mode,180.,2500.,256,dyn,mix))return 1;
  std::uint64_t a=14695981039346656037ULL,b=a;unsigned samples=0;std::uint32_t seed=12345678;
  for(unsigned block=0;block<1100;++block){
   if(block%13==0)for(unsigned k=0;k<3;++k){auto& d=dyn[k];d.dynamics={-18.-double((block+k)%41),1.+double((block+k)%10),double((block+k)%13),.1+double((block+k)%37),10.+double((block+k)%117)};d.mode=(block+k)%2?DetectorMode::Peak:DetectorMode::RMS;d.link=double((block+k)%11)/10.;mix.bands[k]={double((block+k)%31)-15.,double((block+k)%11)/10.,(block+k)%31==0,(block+k)%41==0};}
   if(block==433)dyn[0].dynamics.attackMs=std::numeric_limits<double>::quiet_NaN();
   c.setDynamicsTargets(dyn);c.setMixTargets(mix);c.setRawBypass(block%93<5);
   if(mode==ThreeBandRoutingCore::Mode::minimumPhase&&!c.setIIRCutoffs(150.+double((block/13)%66)*10.,1500.+double((block/13)%66)*100.))return 2;
   if(block==550){c.reset();h.reset();}
   for(unsigned j=0;j<32+(block%4)*17;++j){seed=1664525u*seed+1013904223u;float x=float(double(seed)/4294967296.-.5);seed=1664525u*seed+1013904223u;float y=float(double(seed)/4294967296.-.5);auto v=c.process(x,y,&h);if(!std::isfinite(v.left)||!std::isfinite(v.right))return 3;hash(a,v.left);hash(a,v.right);++samples;}
   ThreeBandHistory::Latest last;if(h.readLatest(last))for(auto band:last.bin){hash(b,band.inputPeak);hash(b,band.outputPeak);hash(b,band.minGain);}
  }
  std::cout<<fs<<','<<int(mode)<<','<<nc<<','<<samples<<','<<a<<','<<b<<'\n';
 }
}
