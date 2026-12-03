#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <iostream>
#include <cstdlib>
#include <thread>
using namespace synthcat::eq;
unsigned checks=0;
void check(bool ok,const char* why){++checks;if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
int main(){
 HostRestoreGate gate;AutomaticHostControls a,b;a.fixed.base.bands[0][enabled]=1;b=a;b.fixed.base.bands[0][gain]=-12;
 AutomaticEQHostController c;check(c.prepare(48000,1,a),"prepare");
 unsigned epoch=0;auto consume=[&](const auto& h,unsigned e)noexcept{if(e!=epoch){c.resetObservation();epoch=e;}c.observe(h);};
 auto dispatch=[&](const auto& h){return gate.dispatch([&]()noexcept{return h;},consume);};
 check(dispatch(b)&&c.acceptedRevision()==1,"first observation");
 gate.begin();check(!dispatch(b),"blocked");gate.end();
 check(dispatch(b)&&c.acceptedRevision()==1,"debounce reset");check(dispatch(b)&&c.acceptedRevision()==2,"post restore accepted");
 check(!gate.dispatch([&]()noexcept{gate.begin();gate.end();return a;},consume),"crossing read rejected");
 gate.begin();gate.begin();gate.end();check(!dispatch(a),"nested restore blocked");gate.end();
 check(dispatch(a)&&dispatch(a)&&c.acceptedRevision()==3,"recovery");
 auto over=b;over.fixed.base.phase=2;over.fixed.global[linearResolution]=2;
 gate.begin();gate.end();check(dispatch(over)&&dispatch(over)&&c.getStatus()==AutomaticEQHostController::Status::needsPrepare&&c.latencySamples()==0&&c.acceptedRevision()==3,"incompatible preset retains bank");
 check(dispatch(b)&&dispatch(b)&&c.getStatus()==AutomaticEQHostController::Status::ready&&c.acceptedRevision()==4,"compatible preset recovers");
 // No publication may run while the restore body is active. Single control
 // producer, one state-restoring thread; no waits or locks on audio.
 std::atomic<bool> inRestore{false},done{false};std::atomic<unsigned> bad{0},published{0};
 std::thread worker([&]{while(!done.load()){gate.dispatch([&]()noexcept{return b;},[&](const auto&,unsigned)noexcept{if(inRestore.load())++bad;std::this_thread::yield();if(inRestore.load())++bad;++published;});}});
 while(published.load()==0)std::this_thread::yield();
 for(unsigned i=0;i<2000;++i){gate.begin();inRestore=true;std::this_thread::yield();inRestore=false;gate.end();if(i%10==0)std::this_thread::yield();}
 done=true;worker.join();check(bad==0,"publication overlapped restore");check(published>0,"concurrent coverage");
 std::cout<<"PASS checks="<<checks<<" restores=2000 publications="<<published<<'\n';
}
