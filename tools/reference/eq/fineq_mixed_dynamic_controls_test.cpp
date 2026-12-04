#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 using C=AutomaticEQHostController;using K=AutomaticEQBridge::Kind;
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u}){
    auto c=std::make_unique<C>();AutomaticHostControls raw;raw.budgetChoice=2;
    auto& d=raw.fixed.base.bands[0];d[enabled]=1;d[dynamic]=1;d[hz]=1000;d[ratio]=1;
    raw.fixed.base.bands[1][enabled]=1;raw.fixed.nodeModes[1]=1;raw.fixed.base.bands[1][range]=0;
    ck(c->prepare(fs,ch,raw)&&c->requestedBank().kind==K::fixed);ck(c->latencySamples()==12000);
    unsigned clock=0;double maxStep=0.,last=0.,energy=0.;unsigned count=0;
    auto feed=[&](unsigned n,bool measure=false){while(n){const unsigned k=std::min(n,64u);float l[64],r[64];
        for(unsigned i=0;i<k;++i){l[i]=r[i]=float(.1*std::sin(6283.185307179586*double(clock++)/fs));}
        float* p[]{l,r};ck(c->processFloat(p,ch,k,[](int,unsigned)noexcept{return KeyPair{};}));
        for(unsigned i=0;i<k;++i){ck(std::isfinite(l[i])&&std::abs(l[i])<1.);if(ch==2)ck(l[i]==r[i]);if(measure){energy+=l[i]*l[i];++count;}maxStep=std::max(maxStep,std::abs(double(l[i])-last));last=l[i];}n-=k;}};
    auto submit=[&](const AutomaticHostControls& s){c->observe(s);c->observe(s);};
    feed(16000);feed(unsigned(fs*.1),true);const auto before=energy/count;
    auto next=raw;next.fixed.base.bands[0][gain]=-6;next.fixed.base.bands[0][attack]=20;
    ck(fixedDynamicControlsOnly(next,raw));submit(next);ck(c->acceptedRevision()==2&&c->requestedBank().revision==1);
    EQDisplaySnapshot snap;unsigned samples=0;bool adopted=false;
    while(samples<unsigned(fs*.1)){feed(64);samples+=64;if(c->tryReadDisplay(snap)&&snap.incrementalRevision>0){adopted=true;break;}}
    ck(adopted&&snap.bankRevision==1);std::cout<<fs<<" Hz / "<<ch<<"ch adoption "<<1000.*samples/fs<<" ms\n";
    feed(12000+unsigned(fs*.1));energy=0;count=0;feed(unsigned(fs*.1),true);
    ck(std::abs(10.*std::log10(energy/count/before)+6.)<.08);ck(maxStep<.04);
    auto geometry=next;geometry.fixed.base.bands[0][hz]=2000;ck(!fixedDynamicControlsOnly(geometry,next));
    auto mixed=next;mixed.fixed.base.bands[0][gain]=-3;mixed.fixed.base.bands[1][hz]=2000;ck(!fixedDynamicControlsOnly(mixed,next));
    submit(geometry);ck(c->requestedBank().revision==2&&c->latencySamples()==12000);
 }
 std::cout<<checks<<" checks passed\n";
}
