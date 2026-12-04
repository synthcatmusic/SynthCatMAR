#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned long long checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<": "<<why<<'\n';std::abort();}}
int main(){
 using C=AutomaticEQHostController;using K=AutomaticEQBridge::Kind;
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u})for(float budget:{0.f,2.f}){
    auto c=std::make_unique<C>(),ref=std::make_unique<C>();AutomaticHostControls initial;initial.budgetChoice=budget;
    auto& d=initial.fixed.base.bands[0];d[enabled]=1;d[dynamic]=1;d[hz]=1000;d[ratio]=1;
    auto& cut=initial.fixed.base.bands[1];cut[enabled]=1;cut[shape]=3;cut[hz]=80;
    ck(c->prepare(fs,ch,initial)&&c->requestedBank().kind==K::hybridIncremental,"prepare hybrid");
    const unsigned reserve=c->latencySamples();unsigned clock=0;
    auto feed=[&](unsigned n,bool compare=false){while(n){const unsigned k=std::min(n,257u);float l[257],r[257],x[257],y[257];
        for(unsigned j=0;j<k;++j){const double t=double(clock++)/fs;l[j]=x[j]=float(.1*std::sin(6283.185307179586*t));r[j]=y[j]=float(.08*std::cos(12566.370614359172*t));}
        auto key=[](int,unsigned)noexcept{return KeyPair{};};float* p[]{l,r};ck(c->processFloat(p,ch,k,key),"process");
        if(compare){float* q[]{x,y};ck(ref->processFloat(q,ch,k,key),"reference process");}
        for(unsigned j=0;j<k;++j){ck(std::isfinite(l[j]),"finite left");if(ch==2)ck(std::isfinite(r[j]),"finite right");if(compare){ck(l[j]==x[j],"exact left");if(ch==2)ck(r[j]==y[j],"exact right");}}n-=k;}};
    auto submit=[&](const AutomaticHostControls& h){c->observe(h);c->observe(h);};
    auto next=initial;auto& dormant=next.fixed.base.bands[2];dormant[hz]=700;dormant[q]=3;dormant[gain]=6;dormant[shelf]=.6f;
    next.fixed.base.bands[1][threshold]=-40;next.fixed.base.bands[1][ratio]=3;
    submit(next);ck(c->acceptedRevision()==2&&c->requestedBank().revision==1,"dormant edit remains inaudible");
    auto invalid=next;invalid.fixed.base.bands[2][q]=NAN;submit(invalid);ck(c->getStatus()==C::Status::rejected&&c->acceptedRevision()==2,"invalid dormant value rejected");
    next.fixed.base.bands[0][gain]=-3;submit(next);
    ck(c->getStatus()==C::Status::ready&&c->acceptedRevision()==3,"active change accepted");
    ck(c->requestedBank().revision==1,"active edit must not rebuild due to earlier dormant edits");
    feed(reserve+unsigned(fs*.12)+257);EQDisplaySnapshot snap;
    ck(c->tryReadDisplay(snap)&&snap.bankRevision==1&&snap.incrementalRevision==2&&std::abs(snap.dynamic[0].appliedDb+3.)<.001,"gain adopted");
    ck(ref->prepare(fs,ch,next),"fresh reference");c->reset();ref->reset();feed(reserve+4096,true);
    next.fixed.base.bands[2][enabled]=1;submit(next);ck(c->requestedBank().revision==2,"enable is structural");
    feed(2*reserve+unsigned(fs*.072)+257);ck(c->activeBank().revision==2&&c->latencySamples()==reserve,"new bank active, same PDC");
    ck(ref->prepare(fs,ch,next),"enabled fresh reference");c->reset();ref->reset();feed(reserve+4096,true);
 }
 FixedEQConfiguration old,changed;changed.eq.audio.slots[2].hz=700.;
 auto legacy=std::make_unique<InteractiveHybridEQBridge>();ck(legacy->prepare(48000.,2,0,old),"legacy prepare");
 ck(legacy->submit(changed)==InteractiveHybridEQBridge::Submit::structural,"legacy submit contract unchanged");
 std::cout<<checks<<" checks passed\n";
}
