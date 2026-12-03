#include "Source/GUI/Modules/EQGraphModel.h"
#include <iostream>
#include <cstdlib>
#include <chrono>
using namespace synthcat;
unsigned checks=0;
void check(bool v,const char* why){++checks;if(!v){std::cerr<<"FAIL "<<why<<'\n';std::exit(1);}}
int main(int argc,char** argv){
 using namespace gui;using namespace eq;
 const bool concurrentOnly=argc>1&&std::string(argv[1])=="concurrent";
 if(!concurrentOnly){
 for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
    EQGraphScale s(fs);check(s.topHz<fs*.5&&s.topHz<=30000.,"Nyquist and parameter range");
    for(int i=0;i<=10000;++i){const double x=i/10000.;check(std::abs(s.x(s.frequency(x))-x)<1e-12,"log inverse");check(std::abs(s.y(s.gain(x))-x)<1e-12,"gain inverse");}
    check(s.frequency(-1)==10.,"left clamp");check(s.frequency(2)<=s.topHz*(1.+1e-14),"right clamp");
 }
 for(double fs:{44100.,48000.,96000.,192000.})for(unsigned ch:{1u,2u})for(auto mode:{HostEQMode::minimum,HostEQMode::analogExperimental,HostEQMode::linear}){
    EQGraphRequest r;r.rate=fs;r.channels=ch;r.config.mode=mode;r.config.resolution=LinearResolution::low;r.revision=123;
    auto& b=r.config.eq.audio.slots[0];b.enabled=true;b.hz=1000;b.gainDb=-12.;b.q=1.2;b.placement=ch==1?Placement::stereo:Placement::left;
    auto g=buildEQGraph(r);check(g.valid&&g.rate==fs&&g.channels==ch&&g.revision==123,"valid metadata");check(g.enabled[0]&&!g.enabled[1],"band enable");
    EQGraphScale scale(fs);EQResponsePreview ref;check(ref.prepare(fs,ch,r.config),"reference prepare");
    for(unsigned i=0;i<g.points;++i){EQResponsePreview::Matrix m;EQResponsePreview::Complex h;const auto f=scale.frequency(double(i)/(g.points-1));check(ref.matrix(f,m)&&ref.bandResponse(0,f,h),"reference sample");
        const auto db=[](double z){return 20.*std::log10(std::max(1e-10,z));};check(std::abs(g.left[i]-db(std::abs(m[0])))<1e-5,"left curve");check(std::abs(g.bands[0][i]-db(std::abs(h)))<1e-5,"band curve");
        check(ch==1?g.left[i]==g.right[i]:std::abs(g.right[i])<1e-5,"right isolation");
    }
 }
 // Independent M/S projection: H_mid, side=1; row power sqrt((|H|^2+1)/2).
 EQGraphRequest r;auto& b=r.config.eq.audio.slots[0];b.enabled=true;b.hz=800.;b.gainDb=9.;b.q=2.;b.placement=Placement::mid;
 auto g=buildEQGraph(r);check(g.valid,"M/S graph");for(unsigned i=0;i<g.points;++i){const auto amp=std::pow(10.,g.bands[0][i]/20.);check(std::abs(g.left[i]-10.*std::log10((amp*amp+1.)/2.))<1e-5,"independent M/S row power");check(g.left[i]==g.right[i],"symmetric row power");}
 r.config.mode=HostEQMode::linear;r.config.eq.audio.slots[0].shape=SlotShape::allPass;check(!buildEQGraph(r).valid,"invalid linear all pass");
 r.config.mode=HostEQMode::minimum;r.config.eq.audio.slots[0].shape=SlotShape::bell;r.channels=1;check(!buildEQGraph(r).valid,"invalid mono placement");r.channels=2;
 }
 EQGraphRequest r;auto& slot=r.config.eq.audio.slots[0];slot.enabled=true;slot.placement=Placement::mid;slot.hz=800.;slot.q=2.;
 EQGraphWorker worker;constexpr unsigned last=2000;unsigned newest=0,received=0;
 for(unsigned i=1;i<=last;++i){r.revision=i;r.config.eq.audio.slots[0].gainDb=double(i%50)-25.;worker.request(r);EQGraphResult result;if(worker.read(result)){check(result.revision>newest&&result.revision<=i&&result.valid,"ordered completed snapshots");newest=static_cast<unsigned>(result.revision);++received;}}
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
 while(newest<last&&std::chrono::steady_clock::now()<deadline){EQGraphResult result;if(worker.read(result)){check(result.revision>newest&&result.revision<=last&&result.valid,"ordered final snapshots");newest=static_cast<unsigned>(result.revision);++received;if(newest==last){auto ref=buildEQGraph(r);check(ref.left==result.left&&ref.right==result.right,"latest wins");}}else std::this_thread::sleep_for(std::chrono::milliseconds(1));}
 check(newest==last,"latest request completed");
 for(unsigned i=last+1;i<=last+64;++i){r.revision=i;r.rate=(i%2)?44100.:96000.;r.channels=(i%2)?2:1;slot.placement=r.channels==1?Placement::stereo:Placement::mid;slot.gainDb=double(i%40)-20.;worker.request(r);
    EQGraphResult result;const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);bool got=false;
    while(std::chrono::steady_clock::now()<end){if(worker.read(result)){got=true;break;}std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    check(got&&result.valid&&result.revision==i&&result.rate==r.rate&&result.channels==r.channels,"interleaved rate and channel changes");++received;
    const auto ref=buildEQGraph(r);check(ref.left==result.left&&ref.right==result.right&&ref.bands[0]==result.bands[0],"interleaved curve equality");
 }

 std::cout<<checks<<" checks, "<<received<<" worker results from "<<last+64<<" requests; PASS\n";
}
