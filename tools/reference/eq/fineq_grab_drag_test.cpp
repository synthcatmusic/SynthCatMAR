#include "Source/GUI/Modules/FineQGrabDrag.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double range:{3.,6.,12.,30.}){
    double gain=99.;ck(spectrumDragGain(0.,200.,range,gain)&&gain==0.);
    ck(spectrumDragGain(50.,200.,range,gain)&&gain==-range/2.);
    ck(spectrumDragGain(-50.,200.,range,gain)&&gain==range/2.);
    ck(spectrumDragGain(1000.,200.,range,gain)&&gain==-range);
    ck(spectrumDragGain(-1000.,200.,range,gain)&&gain==range);
    ck(!spectrumDragGain(NAN,200.,range,gain));ck(!spectrumDragGain(2.,0.,range,gain));
 }
 double gain=0.;ck(!spectrumDragGain(1.,200.,7.,gain));ck(!spectrumDragGain(1.,INFINITY,30.,gain));
 for(double rate:{44100.,48000.,96000.})for(unsigned channels:{1u,2u})for(double x:{0.01,.5,.99})for(double db:{-30.,-6.,0.,6.,30.}){
    State s;Edit e;ck(proposeGrabBell(s,x,db,rate,channels,e)==Result::ok&&e.valid&&e.slot==0);
    ck(e.after.base.bands[0][synthcat::eq::enabled]==1.f&&e.after.base.bands[0][synthcat::eq::shape]==0.f&&e.after.base.bands[0][synthcat::eq::gain]==db);
    ck(sameState(e.before,s));auto next=e.after;next.base.bands[0]=s.base.bands[0];ck(sameState(next,s));
    ck(commit(s,e)==Result::ok);ck(commit(s,e)==Result::stale);
 }
 State s;Edit e;ck(proposeGrabBell(s,.5,31.,48000.,2,e)==Result::invalid&&!e.valid);
 ck(proposeGrabBell(s,.5,NAN,48000.,2,e)==Result::invalid&&!e.valid);
 ck(proposeGrabBell(s,-.1,0.,48000.,2,e)==Result::invalid&&!e.valid);
 for(auto& b:s.base.bands)b[synthcat::eq::enabled]=1.f;
 ck(proposeGrabBell(s,.5,0.,48000.,2,e)==Result::full&&!e.valid);
 std::cout<<checks<<" checks passed\n";
}
