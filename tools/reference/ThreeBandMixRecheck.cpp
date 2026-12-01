#include "Source/DSP/Dynamics/ThreeBandMixCore.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <random>
#include <chrono>
using namespace synthcat::dynamics;
static unsigned long long checks=0;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
static bool bits(float a,float b){return std::memcmp(&a,&b,sizeof a)==0;}
int main(){
 std::mt19937 rng(481);std::uniform_real_distribution<float> u(-1.f,1.f);
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u})for(int nc:{1,2}){
  ThreeBandMixCore a,b,neutral;std::array<ThreeBandSettings,3> dyn{}; for(auto& d:dyn)d.dynamics={-24.,4.,6.,2.,80.};
  check(a.prepare(fs,nc,180.,2500.,p,dyn)&&b.prepare(fs,nc,180.,2500.,p,dyn)&&neutral.prepare(fs,nc,180.,2500.,p));
  size_t d=a.latencySamples(); check(d==size_t(std::llround(fs*.02))+p);size_t n=3*d+16000;
  std::vector<float> l(n),r(n),bl(n),br(n),al(n),ar(n);for(size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng);}
  l[5]=-0.f;r[7]=std::numeric_limits<float>::quiet_NaN();l[11]=std::numeric_limits<float>::infinity();bl=l;br=r;
  size_t step=std::size_t(std::llround(fs*.02))/2+13;auto settings=[&](size_t i){ThreeBandMixSettings s;size_t phase=(i/step)%8;s.bands[0].makeupDb=phase*2.;s.bands[1].mix=.2;s.bands[2].solo=phase==3;s.bands[2].mute=phase==4;s.mix=phase==5?0.:1.;s.bypass=phase==6;return s;};
  for(size_t i=0;i<n;++i){a.setTargets(settings(i));auto x=a.process(l[i],r[i]);al[i]=x.left;ar[i]=x.right;auto y=neutral.process(l[i],r[i]);auto finite=[](float v){return std::isfinite(v)?v:0.f;};float dl=i<d?0.f:finite(l[i-d]),dr=nc==1?dl:i<d?0.f:finite(r[i-d]);check(bits(y.left,dl)&&bits(y.right,dr));check(std::isfinite(x.left)&&std::isfinite(x.right));if(nc==1)check(bits(x.left,x.right));}
  for(size_t i=0;i<n;){b.setTargets(settings(i));size_t k=std::min({n-i,step-i%step,size_t(1+rng()%2048)});float* ptr[]{bl.data()+i,br.data()+i};check(b.processBlock(ptr,nc,int(k)));i+=k;}
  for(size_t i=0;i<n;++i)check(bits(al[i],bl[i])&&(nc==1||bits(ar[i],br[i])));
  ThreeBandMixSettings s;s.bypass=true;a.setTargets(s);a.reset();for(size_t i=0;i<d+10;++i){auto x=a.process(i==0?-0.f:.75f,.5f);if(i==d)check(bits(x.left,-0.f));if(i>d)check(x.left==.75f&&x.right==(nc==1?.75f:.5f));}
 }
 std::cout<<"Independent mix recheck: "<<checks<<" checks passed (36 configurations)\n";
}
