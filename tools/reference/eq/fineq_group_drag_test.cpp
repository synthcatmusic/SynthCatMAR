#include "Source/GUI/Modules/FineQGroupDrag.h"
#include <iostream>
#include <cstdlib>
#include <limits>
using namespace synthcat::gui::fineq;
namespace eq=synthcat::eq;
int main(){unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u}){
 State s;s.base.bands[0][eq::enabled]=1;s.base.bands[0][eq::hz]=100;s.base.bands[0][eq::gain]=-5;s.base.bands[0][eq::q]=1;
 s.base.bands[2][eq::enabled]=1;s.base.bands[2][eq::hz]=1000;s.base.bands[2][eq::gain]=10;s.base.bands[2][eq::q]=2;
 s.base.bands[3][eq::enabled]=1;s.base.bands[3][eq::shape]=3;s.base.bands[3][eq::hz]=30;s.spectral[7][eq::spEnabled]=1;
 Selection targets;targets.set(0);targets.set(2);targets.set(3);
 for(auto axis:{DragAxis::both,DragAxis::frequency,DragAxis::gain,DragAxis::quality})for(bool fine:{false,true})for(double dx:{-2.,-.3,0.,.3,2.})for(double dy:{-2.,-.2,0.,.2,2.}){
  State out;ck(proposeGroupDrag(s,targets,dx,dy,axis,fine,rate,ch,out)==Result::ok);
  const auto& a=out.base.bands[0];const auto& b=out.base.bands[2];const auto& c=out.base.bands[3];
  ck(std::abs(double(b[eq::hz])/a[eq::hz]-10.)<.00001);ck(std::abs(double(c[eq::hz])/a[eq::hz]-.3)<.000001);
  ck(std::abs(double(b[eq::gain])-a[eq::gain]-15.)<.00001);ck(c[eq::gain]==0);ck(std::abs(double(b[eq::q])/a[eq::q]-2.)<.00001);
  ck(out.spectral==s.spectral&&out.global==s.global);for(unsigned i=0;i<noSlot;++i)if(!targets[i])ck(out.base.bands[i]==s.base.bands[i]);
  if(axis==DragAxis::gain||axis==DragAxis::quality)ck(a[eq::hz]==100);
  if(axis==DragAxis::frequency||axis==DragAxis::quality)ck(a[eq::gain]==-5);
  if(axis!=DragAxis::quality)ck(a[eq::q]==1);
 }
 State out,prior=out;ck(proposeGroupDrag(s,targets,std::numeric_limits<double>::quiet_NaN(),0.,DragAxis::both,false,rate,ch,out)==Result::invalid);ck(sameState(out,prior));
 ck(proposeGroupDrag(s,{},0.,0.,DragAxis::both,false,rate,ch,out)==Result::invalid);ck(sameState(out,prior));
}
std::cout<<checks<<" checks passed\n";}
