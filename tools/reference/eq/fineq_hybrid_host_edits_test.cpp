#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 using C=AutomaticEQHostController;using K=AutomaticEQBridge::Kind;
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u})for(float budget:{0.f,2.f}){
    auto c=std::make_unique<C>();AutomaticHostControls raw;raw.budgetChoice=budget;
    for(unsigned i=0;i<slotCount;++i){auto& b=raw.fixed.base.bands[i];b[enabled]=1.f;b[shape]=float(i%3);b[placement]=ch==1?0.f:float(i%5);
        b[hz]=float(160.*std::exp2(double(i)/4.));b[q]=1.f;b[dynamic]=float(i%2);b[ratio]=1.f;}
    ck(c->prepare(fs,ch,raw));ck(c->requestedBank().kind==K::hybridIncremental);
    const unsigned reserve=budget==0.f?0:12000;ck(c->latencySamples()==reserve);
    unsigned clock=0;
    auto feed=[&](unsigned n){while(n){const unsigned k=std::min(n,257u);float l[257],r[257];
        for(unsigned j=0;j<k;++j){double t=double(clock++)/fs;l[j]=float(.1*std::sin(6283.185307179586*t));r[j]=float(.08*std::cos(12566.370614359172*t));}
        float* p[]{l,r};ck(c->processFloat(p,ch,k,[](int,unsigned)noexcept{return KeyPair{};}));
        for(unsigned j=0;j<k;++j){ck(std::isfinite(l[j])&&std::abs(l[j])<2.f);if(ch==2)ck(std::isfinite(r[j])&&std::abs(r[j])<2.f);}n-=k;}};
    auto submit=[&](const AutomaticHostControls& h){c->observe(h);c->observe(h);ck(c->getStatus()==C::Status::ready);};
    feed(reserve+unsigned(fs*.04));
    for(unsigned j=1;j<=20;++j){for(unsigned i=0;i<slotCount;++i){auto& b=raw.fixed.base.bands[i];
        b[hz]=float(160.*std::exp2(double(i)/4.)*(.8+.02*j));b[q]=.5f+.1f*float(j);b[gain]=.1f*float(int((j+i)%7)-3);}
        submit(raw);ck(c->requestedBank().revision==1&&c->acceptedRevision()==j+1);feed(64);}
    feed(unsigned(fs*.2)+reserve);EQDisplaySnapshot snap;
    ck(c->tryReadDisplay(snap)&&snap.bankRevision==1&&snap.incrementalRevision==21);
    for(unsigned i=0;i<slotCount;++i)if(i%2)ck(snap.dynamic[i].active&&std::abs(snap.dynamic[i].appliedDb-raw.fixed.base.bands[i][gain])<.001);
    ck(c->activeBank().revision==1&&c->latencySamples()==reserve);
    // Real topology changes remain structural.
    raw.fixed.base.bands[0][shape]=3.f;submit(raw);ck(c->requestedBank().revision==2);
    feed(2*reserve+unsigned(fs*.072)+257);ck(c->activeBank().revision==2&&c->latencySamples()==reserve);
    std::cout<<fs<<" Hz / "<<ch<<"ch / reserve "<<reserve<<": 20 complete frames; bank retained; topology fallback passed\n";
 }
 std::cout<<checks<<" checks passed\n";
}
