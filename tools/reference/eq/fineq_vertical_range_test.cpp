#include "Source/GUI/Modules/FineQGroupDrag.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat::gui::fineq;
namespace eq=synthcat::eq;
int main(){
 unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(double db:{3.,6.,12.,30.}){
    ck(VerticalRange::valid(db));ck(VerticalRange::gain(0.,db)==db&&VerticalRange::gain(1.,db)==-db);
    ck(VerticalRange::y(0.,db)==.5&&VerticalRange::tickStep(db)*3==db);
    for(int i=0;i<=10000;++i){const double y=i/10000.;const double g=VerticalRange::gain(y,db);ck(std::abs(VerticalRange::y(g,db)-y)<1e-14);ck(VerticalRange::nodeY(g,db)>=0.&&VerticalRange::nodeY(g,db)<=1.);}
    for(double g:{-200.,-31.,31.,200.}){ck(g<0?VerticalRange::y(g,db)>1.:VerticalRange::y(g,db)<0.);ck(VerticalRange::nodeY(g,db)==(g<0?1.:0.));}
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u})for(auto mode:{Mode::stationary,Mode::dynamic,Mode::spectral}){
        State s;Edit ed;ck(proposeCreate(s,{},mode,.5,.25,fs,ch,ed,eq::HostControls{},db)==Result::ok);ck(ed.after.base.bands[ed.slot][eq::gain]==float(db/2.));ck(commit(s,ed)==Result::ok);
        ck(proposeCreate(s,{},mode,.5,.75,fs,ch,ed,eq::HostControls{},db)==Result::ok);ck(commit(s,ed)==Result::ok);
        Selection selected;selected.set(0);selected.set(1);State next;
        ck(proposeGroupDrag(s,selected,0.,-.1,DragAxis::gain,false,fs,ch,next,db)==Result::ok);
        ck(std::abs(next.base.bands[0][eq::gain]-s.base.bands[0][eq::gain]-.2*db)<1e-5);
        ck(std::abs(next.base.bands[1][eq::gain]-s.base.bands[1][eq::gain]-.2*db)<1e-5);
        ck(next.nodeModes==s.nodeModes&&next.global==s.global&&next.spectral==s.spectral);
        ck(proposeGroupDrag(s,selected,.05,0.,DragAxis::frequency,false,fs,ch,next,db)==Result::ok);ck(next.base.bands[0][eq::gain]==s.base.bands[0][eq::gain]);
        s.base.bands[0][eq::gain]=29.f;s.base.bands[1][eq::gain]=20.f;
        ck(proposeGroupDrag(s,selected,0.,-1.,DragAxis::gain,false,fs,ch,next,db)==Result::ok);ck(next.base.bands[0][eq::gain]==30.f&&next.base.bands[1][eq::gain]==21.f);
        const auto before=next;ck(proposeGroupDrag(s,selected,0.,.1,DragAxis::gain,false,fs,ch,next,0.)==Result::invalid);ck(sameState(next,before));
    }
 }
 for(double invalid:{0.,-3.,4.,60.,std::numeric_limits<double>::quiet_NaN()}){State s;Edit ed;ck(!VerticalRange::valid(invalid));ck(proposeCreate(s,{},Mode::stationary,.5,.5,48000.,2,ed,eq::HostControls{},invalid)==Result::invalid);ck(!ed.valid);}
 std::cout<<checks<<" checks passed\n";
}
