#include "Source/GUI/Modules/FineQEffectiveResponse.h"
#include <iostream>
#include <cstdlib>
using namespace synthcat;
using namespace synthcat::gui;
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<" "<<why<<'\n';std::exit(1);}}
int main(){
 using namespace eq;
 for(double fs:{44100.,48000.,96000.,192000.})for(unsigned ch:{1u,2u})for(auto mode:{HostEQMode::minimum,HostEQMode::analogExperimental,HostEQMode::linear})for(bool spectral:{false,true}){
    EffectiveRequest r;r.generation=42;r.config.mode=mode;r.config.resolution=LinearResolution::low;
    auto& s=r.snapshot;s.sampleRate=fs;s.channels=ch;s.mode=mode;s.bankRevision=7;s.sampleClock=1024;
    for(unsigned i=0;i<3;++i){auto& b=r.config.eq.audio.slots[i];b.enabled=true;b.hz=400.*(i+1);b.q=1.2;b.gainDb=3.-4.*i;b.placement=ch==1?Placement::stereo:static_cast<Placement>(i+2);b.shape=static_cast<SlotShape>(i);
        if(mode!=HostEQMode::linear&&i!=1){r.config.eq.dynamics[i].enabled=true;s.dynamic[i].active=true;s.dynamic[i].appliedDb=9.-8.*i;}}
    r.config.spectralEnabled=spectral;r.config.fft=8192;
    if(spectral){s.spectral.frames=5;s.spectral.channels=ch;s.spectral.bins=4097;
        for(unsigned c=0;c<ch;++c)for(unsigned k=0;k<4097;++k)s.spectral.attenuation[c][k]=float((k%7==3?15:2)+c*3);}
    EQGraphRequest req{r.config,fs,ch,1};const auto base=buildEQGraph(req);ck(base.valid,"base");r.left=base.left;r.right=base.right;
    auto v=buildEffectiveResponse(r);if(mode==HostEQMode::linear&&!spectral){ck(!v.valid,"no processing overlay");continue;}
    ck(v.valid&&v.generation==42&&v.bankRevision==7&&v.sampleClock==1024,"metadata");ck(v.count>=321&&v.count<=v.capacity,"count");
    ck(v.points[0].x==0.&&v.points[v.count-1].x==1.,"endpoints");
    // Reference: independently modify the frozen configuration, then obtain
    // the matrix row powers on the original parametric grid.
    auto applied=r.config;for(unsigned i=0;i<slotCount;++i)if(s.dynamic[i].active)applied.eq.audio.slots[i].gainDb=s.dynamic[i].appliedDb;
    EQResponsePreview oracle;ck(oracle.prepare(fs,ch,applied),"oracle");EQGraphScale scale(fs);unsigned grid=0;
    for(unsigned i=0;i<v.count;++i){const auto p=v.points[i];ck(i==0||p.x>=v.points[i-1].x,"monotonic");ck(std::isfinite(p.left)&&std::isfinite(p.right),"finite");if(ch==1)ck(p.left==p.right,"mono");
        if(grid<321&&p.x==double(grid)/320.){const auto hz=scale.frequency(p.x);EQResponsePreview::Matrix m;ck(oracle.matrix(hz,m),"matrix");
            for(unsigned c=0;c<ch;++c){double cut=0.;if(spectral){const double k=hz*8192./fs;const auto j=unsigned(k);cut=s.spectral.attenuation[c][j]+(k-j)*(s.spectral.attenuation[c][j+1]-s.spectral.attenuation[c][j]);}
                const double db=20.*std::log10(std::max(1.e-10,std::hypot(std::abs(m[c*2]),std::abs(m[c*2+1]))))-cut;
                ck(std::abs((c?p.right:p.left)-db)<2.e-5,"matrix and channel-specific cut");}++grid;}
    }
    ck(grid==321,"all parametric points");if(spectral){unsigned actual=0;for(unsigned k=1;k<4097;++k)if(k*fs/8192.>10.&&k*fs/8192.<scale.topHz)++actual;ck(v.count>=321+actual-1,"FFT bins retained");}
    s.targetRevision=8;ck(!buildEffectiveResponse(r).valid,"transition invalid");s.targetRevision=0;
    if(spectral){s.spectral.frames=0;ck(!buildEffectiveResponse(r).valid,"missing frame");s.spectral.frames=5;s.spectral.attenuation[0][1]=-1.f;ck(!buildEffectiveResponse(r).valid,"invalid cuts");}
    else{s.dynamic[0].appliedDb=31.;ck(!buildEffectiveResponse(r).valid,"gain bounds");}
 }
 // Independent analytical M/S and channel cut reference at the centre bin.
 EffectiveRequest r;r.config.spectralEnabled=true;r.config.fft=2048;auto& b=r.config.eq.audio.slots[0];b.enabled=true;b.hz=EQGraphScale(48000.).frequency(.5);b.gainDb=0.;b.placement=Placement::mid;r.config.eq.dynamics[0].enabled=true;
 auto& s=r.snapshot;s.sampleRate=48000.;s.channels=2;s.sampleClock=2048;s.bankRevision=1;s.dynamic[0].active=true;s.dynamic[0].appliedDb=12.;s.spectral.frames=1;s.spectral.bins=1025;s.spectral.channels=2;s.spectral.attenuation[0].fill(3.f);s.spectral.attenuation[1].fill(9.f);
 auto v=buildEffectiveResponse(r);ck(v.valid,"mid");for(unsigned i=0;i<v.count;++i)ck(std::abs(v.points[i].left-v.points[i].right-6.f)<2.e-6,"separate output row attenuation");
 const auto centre=.5;const auto* near=&v.points[0];for(unsigned i=1;i<v.count;++i)if(std::abs(v.points[i].x-centre)<std::abs(near->x-centre))near=&v.points[i];
 ck(std::abs(near->left-(10.*std::log10((std::pow(10.,1.2)+1.)/2.)-3.))<.001,"independent mid power");
 for(auto placement:{Placement::stereo,Placement::left,Placement::right,Placement::mid,Placement::side}){
    b.placement=placement;const auto trace=buildEffectiveResponse(r);ck(trace.valid,"all placements");
    const auto mid=10.*std::log10((std::pow(10.,1.2)+1.)/2.);
    const double l=placement==Placement::stereo||placement==Placement::left?12.:placement==Placement::right?0.:mid;
    const double rr=placement==Placement::stereo||placement==Placement::right?12.:placement==Placement::left?0.:mid;
    bool found=false;for(unsigned i=0;i<trace.count;++i)if(trace.points[i].x==.5){ck(std::abs(trace.points[i].left-(l-3.))<1.e-5&&std::abs(trace.points[i].right-(rr-9.))<1.e-5,"independent routing powers");found=true;break;}ck(found,"centre grid");
 }
 b.placement=Placement::mid;
 EffectiveWorker worker;for(unsigned i=1;i<=200;++i){r.generation=i;worker.request(r);}const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);bool latest=false;while(std::chrono::steady_clock::now()<end){EffectiveResult out;if(worker.read(out)&&out.generation==200){ck(out.valid&&out.count==v.count,"latest wins");latest=true;break;}std::this_thread::sleep_for(std::chrono::milliseconds(1));}ck(latest,"worker completion");
 std::cout<<checks<<" checks passed\n";
}
