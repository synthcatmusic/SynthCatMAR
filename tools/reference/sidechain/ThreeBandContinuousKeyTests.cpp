#include "Source/DSP/Dynamics/ThreeBandDualPhaseCore.h"
#include <iostream>
#include <cstdlib>
using namespace synthcat::dynamics;
using R=ThreeBandRoutingCore; using D=ThreeBandDualPhaseCore; using S=ThreeBandDetectorSources::Source;
int checks=0;
void check(bool x){++checks;if(!x){std::cerr<<"failed at "<<checks<<'\n';std::abort();}}
int main(){
 constexpr double fs=48000,pi=3.14159265358979323846;
 for(int mode=0;mode<4;++mode)for(int band=0;band<3;++band)for(auto src:{S::pre,S::external}){
  const double hz=std::array<double,3>{70.,800.,7000.}[band];
  std::array<ThreeBandSettings,3> settings{};for(auto& b:settings)b.dynamics={-24.,4.,0.,1.,30.};
  ThreeBandMixSettings mix;mix.bands[band].solo=true;
  R::Sources sources{};sources[band]=src;
  R fixed,ref;D dual,dualRef;
  const auto phase=mode%2?R::Mode::linearPhase:R::Mode::minimumPhase;
  if(mode<2){check(fixed.prepare(fs,2,phase,180,2500,256,settings,mix,false,true,sources));check(ref.prepare(fs,2,phase,180,2500,256,settings,mix,false,true));}
  else{check(dual.prepare(fs,2,phase,180,2500,256,settings,mix,false,5.,true,sources));check(dualRef.prepare(fs,2,phase,180,2500,256,settings,mix,false,5.,true));}
  double refPower=0,activePower=0,silentPower=0,referenceSilent=0;
  for(int i=0;i<48000;++i){
   const float wave=std::sin(2*pi*hz*i/fs),programme=.02f*wave,loud=.8f*wave;
   const bool active=i<24000;const float selected=active?loud:0.f;
   // A valid silent selected key must not be replaced by the loud unselected key.
   R::Keys key=src==S::pre?R::Keys{{selected,selected,2},{loud,loud,2}}:R::Keys{{loud,loud,2},{selected,selected,2}};
   auto a=mode<2?fixed.processWithKeys(programme,programme,key):dual.processWithKeys(programme,programme,key);
   auto b=mode<2?ref.processWithKeys(programme,programme,key):dualRef.processWithKeys(programme,programme,key);
   check(std::isfinite(a.left)&&std::isfinite(a.right));
   if(i>=12000&&i<24000){activePower+=double(a.left)*a.left;refPower+=double(b.left)*b.left;}
   if(i>=43200){silentPower+=double(a.left)*a.left;referenceSilent+=double(b.left)*b.left;}
  }
  double ratio=activePower/refPower,quiet=silentPower/referenceSilent;
  std::cout<<"mode="<<mode<<" band="<<band<<" source="<<unsigned(src)<<" active="<<ratio<<" silent="<<quiet<<'\n';
  check(refPower>0&&ratio<.2);check(std::abs(quiet-1.)<1e-4);
 }
 std::cout<<checks<<" checks passed\n";
}
