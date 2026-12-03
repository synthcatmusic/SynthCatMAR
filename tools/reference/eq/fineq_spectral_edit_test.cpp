#include "Source/GUI/Modules/FineQGraphInteraction.h"
#include "Source/GUI/Modules/EQInspectorModel.h"
#include <iostream>
#include <cstdlib>
#include <limits>
using namespace synthcat::gui::fineq;
namespace eq=synthcat::eq;
int main(){unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u})for(unsigned legacy=0;legacy<=24;++legacy){
    State s;for(unsigned i=0;i<legacy;++i)s.spectral[i][eq::spEnabled]=1;const auto initial=s;Edit ed;
    for(unsigned i=0;i<24-legacy;++i){const double x=i%3==0?.05:i%3==1?.5:.95;ck(proposeCreate(s,{},Mode::spectral,x,.6,fs,ch,ed)==Result::ok);ck(ed.slot==i);ck(sameState(s,ed.before));ck(commit(s,ed)==Result::ok);ck(mode(s,i)==Mode::spectral);ck(s.base.bands[i][eq::dynamic]==0);ck(s.base.bands[i][eq::range]==-6);ck(s.spectral==initial.spectral&&s.global==initial.global);ck(commit(s,ed)==Result::stale);}
    auto before=s;ck(proposeCreate(s,{},Mode::spectral,.5,.5,fs,ch,ed)==Result::full);ck(!ed.valid&&sameState(s,before));
    if(legacy<24){Selection t;t.set(0);State next;ck(proposeWheel(s,t,4.,false,Action::adjustRange,fs,ch,next)==Result::ok);ck(next.base.bands[0][eq::range]==-2.f);ck(proposeWheel(next,t,4.,false,Action::adjustRange,fs,ch,before)==Result::ok);ck(before.base.bands[0][eq::range]==0.f);ck(proposeMode(s,0,Mode::stationary,fs,ch,ed)==Result::ok);ck(commit(s,ed)==Result::ok);ck(mode(s,0)==Mode::stationary);ck(proposeMode(s,0,Mode::dynamic,fs,ch,ed)==Result::ok);ck(commit(s,ed)==Result::ok);ck(mode(s,0)==Mode::dynamic);ck(proposeMode(s,0,Mode::spectral,fs,ch,ed)==Result::ok);ck(commit(s,ed)==Result::ok);ck(mode(s,0)==Mode::spectral);}
 }
 State s;Edit ed;ck(proposeCreate(s,{},Mode::stationary,.5,.5,48000,2,ed)==Result::ok);ck(commit(s,ed)==Result::ok);
 for(unsigned f:{eq::shape,eq::placement,eq::range,eq::autoThreshold,eq::autoTiming}){auto old=s.base.bands[0][f];s.base.bands[0][f]=f==eq::shape?3.f:1.f;ck(proposeMode(s,0,Mode::spectral,48000,2,ed)==Result::unsupported);ck(!ed.valid);s.base.bands[0][f]=old;}
 s.base.phase=2;ck(proposeMode(s,0,Mode::dynamic,48000,2,ed)==Result::unsupported);ck(proposeMode(s,0,Mode::spectral,48000,2,ed)==Result::ok);ck(commit(s,ed)==Result::ok);
 float value=99;using namespace synthcat::gui;for(unsigned f=0;f<eq::fieldCount;++f){float requested=eq::hostFields[f].initial;ck(inspectorValue(s,{EQEditScope::band,f},0,0,2,requested,value)==spectralInspectorEditable(f));}
 ck(inspectorValue(s,{EQEditScope::band,eq::range},0,0,2,10,value)&&value==0);ck(!inspectorValue(s,{EQEditScope::band,eq::dynamic},0,0,2,1,value));
 for(unsigned i=0;i<24;++i)s.spectral[i][eq::spEnabled]=i<23?1.f:0.f;
 ck(!inspectorValue(s,{EQEditScope::spectral,eq::spEnabled},0,23,2,1,value));
 ck(inspectorValue(s,{EQEditScope::spectral,eq::spEnabled},0,22,2,0,value));
 std::cout<<checks<<" checks passed\n";
}
