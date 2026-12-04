#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 using C=AutomaticEQHostController;using K=AutomaticEQBridge::Kind;
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u})for(bool reduction:{false,true}){
    auto c=std::make_unique<C>();AutomaticHostControls raw;raw.budgetChoice=2;
    auto& d=raw.fixed.base.bands[0];d[enabled]=1;d[dynamic]=1;d[hz]=3000;d[ratio]=1;
    auto& sp=raw.fixed.base.bands[1];sp[enabled]=1;sp[hz]=3000;sp[threshold]=-50;sp[range]=reduction?-12.f:0.f;raw.fixed.nodeModes[1]=1;
    auto& b=raw.fixed.base.bands[2];b[enabled]=1;b[hz]=1000;b[q]=2;
    ck(c->prepare(fs,ch,raw)&&c->requestedBank().kind==K::fixed);ck(c->latencySamples()==12000);
    unsigned clock=0;double energy=0.,maxStep=0.,last=0.;unsigned count=0;
    auto feed=[&](unsigned n,bool measure=false){while(n){const unsigned k=std::min(n,64u);float l[64],r[64];
        for(unsigned j=0;j<k;++j){const double t=double(clock++)/fs;l[j]=r[j]=float(.1*std::sin(6283.185307179586*t)+(reduction?.09*std::sin(18849.55592153876*t):0.));}
        float* p[]{l,r};ck(c->processFloat(p,ch,k,[](int,unsigned)noexcept{return KeyPair{};}));
        for(unsigned j=0;j<k;++j){ck(std::isfinite(l[j])&&std::abs(l[j])<2.);if(ch==2)ck(l[j]==r[j]);if(measure){energy+=l[j]*l[j];++count;}maxStep=std::max(maxStep,std::abs(double(l[j])-last));last=l[j];}n-=k;}};
    auto submit=[&](const AutomaticHostControls& s){c->observe(s);c->observe(s);ck(c->getStatus()==C::Status::ready);};
    const unsigned warm=unsigned(std::llround(fs*.05)),fade=unsigned(std::llround(fs*.02));
    const unsigned settle=2*(warm+fade)+12000+unsigned(fs*.1);
    feed(16000);feed(unsigned(fs*.1),true);const auto before=energy/count;
    auto next=raw;next.fixed.base.bands[2][gain]=-6;
    ck(fixedStaticGainOnly(next,raw));submit(next);ck(c->requestedBank().revision==1&&c->acceptedRevision()==2);
    EQDisplaySnapshot snap;unsigned samples=0;bool adopted=false;
    while(samples<unsigned(fs*.1)){feed(64);samples+=64;if(c->tryReadDisplay(snap)&&snap.incrementalRevision>0){adopted=true;break;}}
    ck(adopted&&snap.bankRevision==1);feed(settle);
    energy=0;count=0;feed(unsigned(fs*.1),true);if(!reduction)ck(std::abs(10.*std::log10(energy/count/before)+6.)<.08);
    // Rapid frequency/Q/gain changes, including return to exact neutral.
    auto interim=next;interim.fixed.base.bands[2][hz]=2000;interim.fixed.base.bands[2][q]=10;submit(interim);feed(64);
    auto skipped=interim;skipped.fixed.base.bands[2][gain]=9;submit(skipped);
    auto neutral=skipped;neutral.fixed.base.bands[2][gain]=0;submit(neutral);
    ck(c->acceptedRevision()==5&&c->requestedBank().revision==1);feed(settle);
    ck(c->tryReadDisplay(snap)&&snap.bankRevision==1&&snap.incrementalRevision==4&&snap.spectralNodeActive[1]);
    if(reduction)ck(snap.spectralNodePeak[1]>0.f);
    energy=0;count=0;feed(unsigned(fs*.1),true);if(!reduction)ck(std::abs(10.*std::log10(energy/count/before))<.08);
    // The dynamic mailbox remains independent and retains the latest static target.
    auto dynamic=neutral;dynamic.fixed.base.bands[0][gain]=-3;submit(dynamic);feed(settle);
    ck(c->tryReadDisplay(snap)&&snap.incrementalRevision==5&&snap.dynamic[0].active&&std::abs(snap.dynamic[0].appliedDb+3.)<.01);
    auto changed=dynamic;changed.fixed.base.bands[2][gain]=4;changed.fixed.base.bands[2][hz]=1000;submit(changed);feed(settle);
    ck(c->tryReadDisplay(snap)&&snap.incrementalRevision==6&&std::abs(snap.dynamic[0].appliedDb+3.)<.01);
    ck(c->requestedBank().revision==1&&c->activeBank().revision==1&&c->latencySamples()==12000);
    ck(maxStep<.15);
    // A genuine topology change still rebuilds; the new bank gets all saved settings.
    auto shape=changed;
    shape.fixed.base.bands[2][synthcat::eq::shape]=1;
    ck(!fixedStaticGainOnly(shape,changed));submit(shape);ck(c->requestedBank().revision==2);
    std::cout<<fs<<" Hz / "<<ch<<"ch / spectral reduction "<<reduction<<": adoption "<<1000.*samples/fs<<" ms\n";
 }
 std::cout<<checks<<" checks passed\n";
}
