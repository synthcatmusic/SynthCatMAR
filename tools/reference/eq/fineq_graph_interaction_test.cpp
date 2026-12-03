#include "Source/GUI/Modules/FineQGraphInteraction.h"
#include <iostream>
#include <cstdlib>
#include <limits>
using namespace synthcat::gui::fineq;
namespace eq=synthcat::eq;
int main(){unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
State s;Selection visible;std::array<Node,eq::slotCount> nodes{};
for(unsigned i=0;i<noSlot;++i){s.base.bands[i][eq::enabled]=1;s.base.bands[i][eq::hz]=100.f+100.f*float(i);visible.set(i);nodes[i]={i,double(i),double(i%3)};}
for(unsigned a=0;a<noSlot;++a)for(unsigned b=0;b<noSlot;++b){auto r=selectNodes(s,{},a,b,Action::rangeSelection,visible);ck(r.count()==std::max(a,b)-std::min(a,b)+1);for(unsigned i=0;i<noSlot;++i)ck(r[i]==(i>=std::min(a,b)&&i<=std::max(a,b)));auto t=selectNodes(s,r,a,b,Action::toggleSelection,visible);ck(!t[b]);}
for(unsigned a=0;a<noSlot;++a)for(unsigned b=0;b<noSlot;++b){auto r=rectangleSelection(nodes,a,0,b,2);ck(r.count()==std::max(a,b)-std::min(a,b)+1);}
Selection target;target.set(0);target.set(3);s.base.bands[3][eq::shape]=3;s.spectral[7][eq::spEnabled]=1;
for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u}){State out;ck(proposeWheel(s,target,1,false,Action::adjustQ,rate,ch,out)==Result::ok);ck(out.base.bands[0][eq::q]>s.base.bands[0][eq::q]);ck(out.base.bands[3][eq::order]==3.f);ck(out.global==s.global&&out.spectral==s.spectral);for(unsigned i=0;i<noSlot;++i)if(!target[i])ck(out.base.bands[i]==s.base.bands[i]);auto before=out;ck(proposeWheel(s,target,1,false,Action::adjustGain,rate,ch,out)==Result::unsupported);ck(sameState(out,before));ck(proposeWheel(s,target,std::numeric_limits<double>::quiet_NaN(),false,Action::adjustQ,rate,ch,out)==Result::invalid);ck(sameState(out,before));}
std::cout<<checks<<" checks passed\n";}
