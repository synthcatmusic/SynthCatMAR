#include "GUI/Modules/FineQMatchSession.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
namespace eq=synthcat::eq;
int main(){
 unsigned checks=0;auto check=[&](bool ok){++checks;if(!ok){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 using Status=MatchBridge::Status;
 for(double rate:{8000.,44100.,48000.,96000.,192000.,384000.})for(unsigned channels:{1u,2u}){
    MatchBridge::Snapshot snapshot;snapshot.command=3073;
    auto& a=snapshot.takes[0];auto& b=snapshot.takes[1];
    a.rate=b.rate=rate;a.token=2049;b.token=3073;a.status=b.status=Status::complete;
    a.power.fill(.001);MatchProfile::Curve curve{};
    check(matchBandResponse(rate,{eq::Shape::bell,1000,6,1,1},curve));
    for(std::size_t i=0;i<curve.size();++i)b.power[i]=a.power[i]*std::pow(10.,curve[i]/10.);
    State before;eq::HostControls defaults;
    before.base.bands[0][eq::gain]=-3.f; // configured but disabled
    before.base.bands[2][eq::enabled]=1.f;before.base.bands[2][eq::hz]=500.f;
    before.spectral[1][eq::spEnabled]=1.f;
    MatchRequest r;
    check(makeMatchRequest(snapshot,snapshot.command,before,0,rate,channels,1,8,defaults,r)==Result::ok);
    check(r.budget==8);check(matchCaptureCurrent(r,snapshot,snapshot.command));
    const auto p=calculateMatch(r);check(p.result==Result::ok);check(p.fit.count>0);
    check(p.added.count()==p.fit.count);check(p.fit.rms<p.fit.initialRms);
    check(!p.added.test(0)&&!p.added.test(2));check(p.after.base.bands[0]==before.base.bands[0]);
    check(p.after.base.bands[2]==before.base.bands[2]);check(p.after.spectral==before.spectral);check(p.after.global==before.global);
    check(p.predictedGain.valid);check(sameState(p.request.before,before));
    for(unsigned i=0;i<noSlot;++i)if(p.added.test(i)){
      check(p.after.base.bands[i][eq::enabled]==1);check(p.after.base.bands[i][eq::dynamic]==0);
      check(p.after.base.bands[i][eq::placement]==0);check(p.after.nodeModes[i]==0);
    }else check(p.after.base.bands[i]==before.base.bands[i]);
    State regenerated;Selection slots;MatchFit actual;
    check(proposeMatchBands(r,p.fit,regenerated,slots,actual)==Result::ok);
    check(sameState(regenerated,p.after)&&slots==p.added);
    auto invalid=p.fit;invalid.bands[0].shape=eq::Shape::notch;
    check(proposeMatchBands(r,invalid,regenerated,slots,actual)==Result::unsupported);check(slots.none()&&sameState(regenerated,before));
    auto bad=snapshot;bad.takes[0].token++;check(!matchCaptureCurrent(r,bad,snapshot.command));
    check(!matchCaptureCurrent(r,snapshot,snapshot.command+1024));
    bad=snapshot;bad.takes[1].status=Status::capturing;
    check(makeMatchRequest(bad,bad.command,before,0,rate,channels,1,8,defaults,r)==Result::stale);
    check(makeMatchRequest(snapshot,snapshot.command,before,1,rate,channels,1,8,defaults,r)==Result::unsupported);
    check(makeMatchRequest(snapshot,snapshot.command,before,0,rate,channels,0,8,defaults,r)==Result::ok);
    auto zero=calculateMatch(r);check(zero.result==Result::ok&&zero.added.none()&&sameState(zero.after,before));
    State full=before;for(auto& band:full.base.bands)band[eq::gain]=-1.f;
    check(makeMatchRequest(snapshot,snapshot.command,full,0,rate,channels,1,8,defaults,r)==Result::ok);
    check(r.budget==0);auto no=calculateMatch(r);check(no.result==Result::ok&&no.added.none()&&sameState(no.after,full));
    auto linear=before;linear.base.phase=2;
    check(makeMatchRequest(snapshot,snapshot.command,linear,0,rate,channels,1,8,defaults,r)==Result::unsupported);
 }
 MatchBridge::Snapshot snapshot;snapshot.command=3073;for(unsigned i=0;i<2;++i){auto& t=snapshot.takes[i];t.rate=48000;t.token=2049+i*1024;t.status=Status::complete;t.power.fill(.001);}
 MatchRequest r;check(makeMatchRequest(snapshot,snapshot.command,State{},0,48000,2,1,8,eq::HostControls{},r)==Result::ok);
 MatchWorker worker;worker.submit(r);worker.cancel();const auto ticket=worker.submit(r);
 MatchWorker::Completion completion;bool found=false;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(std::chrono::steady_clock::now()<deadline){if(worker.read(completion)){found=true;break;}std::this_thread::sleep_for(std::chrono::milliseconds(1));}
 check(found&&completion.ticket==ticket&&completion.proposal.result==Result::ok);check(!worker.read(completion));
 std::cout<<checks<<" checks PASS\n";
}
