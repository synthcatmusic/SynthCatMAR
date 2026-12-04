#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u}){
    auto live=std::make_unique<AdaptiveHybridSlotEngine>(),old=std::make_unique<AdaptiveHybridSlotEngine>(),next=std::make_unique<AdaptiveHybridSlotEngine>();
    AdaptiveHybridConfiguration a;auto& b=a.audio.slots[0];b.enabled=true;b.hz=1000;b.q=2;b.gainDb=-3.;
    auto& d=a.dynamics[0];d.enabled=true;d.detector.hz=b.hz;d.detector.q=b.q;d.detector.thresholdDb=-40;d.detector.rangeDb=-9;
    auto target=a;target.audio.slots[0].hz=3000;target.audio.slots[0].q=4;target.dynamics[0].detector.hz=3000;target.dynamics[0].detector.q=4;
    ck(live->configure(fs,ch,a)&&old->configure(fs,ch,a)&&next->configure(fs,ch,target));
    unsigned clock=0;auto signal=[&]{double t=double(clock++)/fs;return StereoFrame{.16*std::sin(6283.185307179586*t)+.12*std::sin(18849.55592153876*t),ch==2?.09*std::cos(6283.185307179586*t)+.12*std::sin(18849.55592153876*t):0.};};
    for(unsigned i=0;i<unsigned(fs*.1);++i){auto x=signal();auto y=live->process(x),z=old->process(x);ck(y.left==z.left&&y.right==z.right);}
    PreparedDynamicGeometry p;ck(p.prepare(fs,ch,target.audio.slots[0],target.dynamics[0]));
    auto bad=p;bad.rate=fs+1;ck(!live->adoptPreparedGeometry(0,bad));ck(live->adoptPreparedGeometry(0,p)&&live->geometryBusy());ck(!live->adoptPreparedGeometry(0,p));
    const unsigned warm=unsigned(std::llround(fs*.05)),fade=unsigned(std::llround(fs*.02));
    for(unsigned i=0;i<warm+fade+1024;++i){auto x=signal(),y=live->process(x),o=old->process(x),n=next->process(x);ck(std::isfinite(y.left)&&std::isfinite(y.right));
        if(i<warm)ck(y.left==o.left&&y.right==o.right);
        else if(i+1>=warm+fade)ck(y.left==n.left&&y.right==n.right);
        else {double t=double(i-warm+1)/fade,w=t*t*(3.-2.*t);ck(std::abs(y.left-(o.left+(n.left-o.left)*w))<1e-14&&std::abs(y.right-(o.right+(n.right-o.right)*w))<1e-14);}
    }
    ck(!live->geometryBusy()&&live->settings().audio.slots[0].hz==3000&&live->settings().audio.slots[0].q==4);
    ck(live->reading(0).detector.gainDb==next->reading(0).detector.gainDb);
    // Host controller: active spectral cut, latest queued geometry wins, no structural revision.
    auto c=std::make_unique<AutomaticEQHostController>();AutomaticHostControls raw;raw.budgetChoice=2;
    auto& h=raw.fixed.base.bands[0];h[enabled]=1;h[dynamic]=1;h[hz]=1000;h[q]=2;h[threshold]=-40;h[range]=-9;
    auto& sp=raw.fixed.base.bands[1];sp[enabled]=1;sp[hz]=3000;sp[threshold]=-50;sp[range]=-12;raw.fixed.nodeModes[1]=1;
    ck(c->prepare(fs,ch,raw));ck(c->requestedBank().kind==AutomaticEQBridge::Kind::fixed);
    auto pump=[&](unsigned n){while(n){unsigned k=std::min(n,64u);float l[64],r[64];for(unsigned j=0;j<k;++j){auto x=signal();l[j]=float(x.left);r[j]=float(x.right);}float* ptr[]{l,r};ck(c->processFloat(ptr,ch,k,[](int,unsigned)noexcept{return KeyPair{};}));for(unsigned j=0;j<k;++j){ck(std::isfinite(l[j])&&std::abs(l[j])<2);if(ch==2)ck(std::isfinite(r[j])&&std::abs(r[j])<2);}n-=k;}};
    pump(16000);EQDisplaySnapshot snap;ck(c->tryReadDisplay(snap)&&snap.spectral.frames>0&&snap.spectralNodeActive[1]&&snap.spectralNodePeak[1]>0);
    auto update=[&](float f,float quality){raw.fixed.base.bands[0][hz]=f;raw.fixed.base.bands[0][q]=quality;c->observe(raw);c->observe(raw);ck(c->getStatus()==AutomaticEQHostController::Status::ready&&c->requestedBank().revision==1);};
    update(10,.1f);pump(64);update(30000,30);update(3000,4);pump(warm+fade+64);pump(warm+fade+16000);
    ck(c->tryReadDisplay(snap)&&snap.bankRevision==1&&snap.incrementalRevision==3&&snap.spectralNodeActive[1]&&snap.spectralNodePeak[1]>0);
    ck(c->latencySamples()==12000&&c->activeBank().revision==1);
    std::cout<<fs<<" Hz / "<<ch<<"ch: local warm+fade "<<1000.*(warm+fade)/fs<<" ms, spectral frames "<<snap.spectral.frames<<'\n';
 }
 std::cout<<checks<<" checks passed\n";
}
