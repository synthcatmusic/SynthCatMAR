#include "Source/DSP/EQ/AutomaticEQBridge.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 using E=AutomaticEQBridge;using S=E::Submit;
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u}){
    auto e=std::make_unique<E>(),ref=std::make_unique<E>();
    FixedEQConfiguration a,b,c;
    auto& band=a.eq.audio.slots[0];band.enabled=true;band.hz=1000.;band.gainDb=-3.;
    b=a;b.mode=HostEQMode::analogExperimental;
    c=a;c.eq.audio.slots[0].shape=SlotShape::highShelf;c.eq.audio.slots[0].gainDb=4.;
    ck(e->prepare(fs,ch,12000,a)&&ref->prepare(fs,ch,12000,a));
    unsigned clock=0;
    auto feed=[&](unsigned n){while(n){const unsigned k=std::min(n,64u);float l[64],r[64],x[64],y[64];
        for(unsigned j=0;j<k;++j){const double t=double(clock++)/fs;l[j]=x[j]=float(.2*std::sin(6283.185307179586*t));r[j]=y[j]=float(.13*std::cos(12566.370614359172*t));}
        float* p[]{l,r};float* q[]{x,y};ck(e->process(p,ch,k)&&ref->process(q,ch,k));
        for(unsigned j=0;j<k;++j){ck(std::isfinite(l[j])&&l[j]==x[j]);if(ch==2)ck(std::isfinite(r[j])&&r[j]==y[j]);}n-=k;}};
    const auto warm=e->warmFrames(),fade=e->fadeIntervals(),total=warm+fade+1;
    feed(12000);ck(e->submit(b)==S::structural);feed(warm/2);
    ck(e->activeBank().revision==1&&e->requestedBank().revision==2);
    ck(e->submit(c)==S::structural&&ref->submit(c)==S::structural);
    feed(warm+1);ck(e->activeBank().revision==1);
    feed(fade);ck(e->activeBank().revision==3&&ref->activeBank().revision==2);
    feed(2048);ck(e->latencySamples()==12000&&ref->latencySamples()==12000);
    std::cout<<fs<<" Hz / "<<ch<<"ch: replacement active after "<<total<<" samples; old serial schedule "<<total+(total-warm/2)<<" samples\n";
    // An audible fade must finish even when a newer structural request arrives.
    ck(e->submit(b)==S::structural&&ref->submit(b)==S::structural);
    feed(warm+2);ck(e->activeBank().revision==3);
    ck(e->submit(a)==S::structural);feed(fade-1);ck(e->activeBank().revision==4&&ref->activeBank().revision==3);
    ck(ref->submit(a)==S::structural);feed(total);ck(e->activeBank().revision==5&&ref->activeBank().revision==4);
    feed(2048);
 }
 std::cout<<checks<<" checks passed\n";
}
