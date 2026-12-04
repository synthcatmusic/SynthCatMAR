#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double fs:{44100.,48000.,96000.}){
    constexpr unsigned block=64;
    auto c=std::make_unique<AutomaticEQHostController>();
    AutomaticHostControls raw;raw.budgetChoice=2;auto& b=raw.fixed.base.bands[0];b[enabled]=1.f;b[hz]=1000.f;
    ck(c->prepare(fs,2,raw));ck(c->latencySamples()==12000);
    auto pump=[&]{float l[block]{},r[block]{};float* p[]{l,r};ck(c->processFloat(p,2,block,[](int,unsigned)noexcept{return KeyPair{};}));};
    auto edit=raw;edit.fixed.base.bands[0][gain]=-6.f;
    c->observe(edit);ck(c->acceptedRevision()==1);c->observe(edit);ck(c->acceptedRevision()==2&&c->requestedBank().revision==1);
    EQDisplaySnapshot snap;unsigned samples=0;bool adopted=false;
    while(samples<unsigned(fs*.2)){pump();samples+=block;if(c->tryReadDisplay(snap)&&snap.incrementalRevision>0){adopted=true;break;}}
    ck(adopted);const auto staticSamples=samples;
    auto structural=edit;structural.fixed.base.bands[0][dynamic]=1.f;
    c->observe(structural);c->observe(structural);ck(c->acceptedRevision()==3&&c->requestedBank().revision==2&&c->activeBank().revision==1);
    samples=0;const auto expected=24000u+unsigned(std::llround(fs*.05))+unsigned(std::llround(fs*.02))+1u;
    while(c->activeBank().revision!=2&&samples<expected+2*block){pump();samples+=block;}
    ck(c->activeBank().revision==2&&samples>=expected&&samples<expected+block);ck(c->latencySamples()==12000);
    const auto structuralSamples=samples;
    raw.fixed.nodeModes[0]=1;raw.fixed.base.bands[0][range]=-12;
    ck(c->prepare(fs,2,raw));
    for(unsigned n=0;n<unsigned(fs*.2);n+=block)pump();
    c->tryReadDisplay(snap);ck(snap.spectral.frames>0&&snap.incrementalRevision==0);
    edit=raw;edit.fixed.base.bands[0][hz]=2000.f;edit.fixed.base.bands[0][q]=2.f;
    ck(spectralMaskOnly(edit,raw));c->observe(edit);ck(c->acceptedRevision()==1);c->observe(edit);ck(c->acceptedRevision()==2&&c->requestedBank().revision==1);
    samples=0;adopted=false;while(samples<unsigned(fs*.4)){pump();samples+=block;if(c->tryReadDisplay(snap)&&snap.incrementalRevision>0){adopted=true;break;}}
    ck(adopted&&c->activeBank().revision==1&&c->latencySamples()==12000);
    std::cout<<fs<<" Hz: static observed "<<1000.*staticSamples/fs<<" ms; structural active "<<1000.*structuralSamples/fs<<" ms; spectral mask observed "<<1000.*samples/fs<<" ms (audio sample time, after acceptance)\n";
 }
 std::cout<<checks<<" checks passed\n";
}
