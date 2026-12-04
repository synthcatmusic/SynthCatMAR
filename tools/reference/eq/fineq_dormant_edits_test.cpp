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
    auto a=std::make_unique<C>(),ref=std::make_unique<C>();
    AutomaticHostControls initial;initial.budgetChoice=2;
    initial.fixed.base.bands[0][enabled]=1;initial.fixed.base.bands[0][dynamic]=1;
    initial.fixed.base.bands[1][enabled]=1;initial.fixed.nodeModes[1]=1;
    initial.fixed.base.bands[2][enabled]=1;
    ck(a->prepare(fs,ch,initial)&&ref->prepare(fs,ch,initial));ck(a->requestedBank().kind==K::fixed);
    unsigned clock=0;
    auto feed=[&](unsigned n){while(n){const unsigned k=std::min(n,64u);float l[64],r[64],x[64],y[64];
        for(unsigned j=0;j<k;++j){const double t=double(clock++)/fs;l[j]=x[j]=float(.2*std::sin(6283.185307179586*t));r[j]=y[j]=float(.13*std::cos(12566.370614359172*t));}
        float* p[]{l,r};float* q[]{x,y};auto key=[](int,unsigned)noexcept{return KeyPair{};};ck(a->processFloat(p,ch,k,key)&&ref->processFloat(q,ch,k,key));
        for(unsigned j=0;j<k;++j){ck(std::isfinite(l[j])&&l[j]==x[j]);if(ch==2)ck(std::isfinite(r[j])&&r[j]==y[j]);}n-=k;}};
    auto submit=[](C& c,const AutomaticHostControls& s){c.observe(s);c.observe(s);};
    feed(16000);
    auto next=initial;auto& neutral=next.fixed.base.bands[2];neutral[hz]=3600;neutral[q]=4;neutral[threshold]=-40;
    next.fixed.base.bands[3][gain]=9;next.fixed.base.bands[3][hz]=700;next.fixed.base.bands[3][q]=2;
    submit(*a,next);ck(a->acceptedRevision()==2&&a->requestedBank().revision==1);feed(4096);
    auto invalid=next;invalid.fixed.base.bands[3][q]=NAN;submit(*a,invalid);ck(a->getStatus()==C::Status::rejected&&a->acceptedRevision()==2);
    next.fixed.base.bands[1][hz]=1700;next.fixed.base.bands[2][hz]=4000;auto spectral=initial;spectral.fixed.base.bands[1][hz]=1700;
    submit(*a,next);submit(*ref,spectral);ck(a->acceptedRevision()==3&&a->requestedBank().revision==1&&ref->requestedBank().revision==1);feed(16000);
    // Making the neutral gain audible still requires a real structural update.
    next.fixed.base.bands[2][gain]=5;submit(*a,next);submit(*ref,next);
    ck(a->acceptedRevision()==4&&a->requestedBank().revision==2&&ref->requestedBank().revision==2);feed(24000+unsigned(fs*.071)+64);
    ck(a->activeBank().revision==2&&a->latencySamples()==12000);
    // Disabled edits are retained in the next complete request.
    next.fixed.base.bands[3][enabled]=1;submit(*a,next);submit(*ref,next);
    ck(a->requestedBank().revision==3);feed(24000+unsigned(fs*.071)+64);
    ck(a->activeBank().revision==3);
 }
 AutomaticHostControls x,y; x.fixed.base.bands[0][enabled]=y.fixed.base.bands[0][enabled]=1; x.fixed.base.bands[0][hz]=3000;
 ck(withoutDormantEdits(x,y,K::staticIncremental).fixed.base.bands[0][hz]==3000);
 ck(withoutDormantEdits(x,y,K::hybridIncremental).fixed.base.bands[0][hz]==1000);
 x.fixed.nodeModes[0]=y.fixed.nodeModes[0]=1;ck(withoutDormantEdits(x,y,K::fixed).fixed.base.bands[0][hz]==3000);
 std::cout<<checks<<" checks passed\n";
}
