#include "Source/DSP/EQ/InteractiveHybridEQBridge.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>
using namespace synthcat::eq;
using Bridge=InteractiveHybridEQBridge;
using S=Bridge::Submit;
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
FixedEQConfiguration initial(unsigned ch){
    FixedEQConfiguration c;
    for(unsigned i=0;i<slotCount;++i){auto& b=c.eq.audio.slots[i];auto& d=c.eq.dynamics[i];b.enabled=true;b.shape=static_cast<SlotShape>(i%3);b.placement=static_cast<Placement>(i%(ch==1?2:5));b.hz=80.*std::pow(160.,double(i)/(slotCount-1));b.q=1.;b.gainDb=0.;d.enabled=i%2==1;d.detector.hz=b.hz;d.detector.q=b.q;d.detector.ratio=1.;d.detector.rangeDb=-6.;}
    return c;
}
FixedEQConfiguration edit(FixedEQConfiguration c,unsigned tick){
    for(unsigned i=0;i<slotCount;++i){auto& b=c.eq.audio.slots[i];auto& d=c.eq.dynamics[i];b.hz*=1.+.04*(tick%9);b.q=.5+.1*((tick+i)%19);b.gainDb=.3*double(int((tick+i)%9)-4);d.detector.hz=b.hz;d.detector.q=b.q;d.detector.attackMs=5.+tick%30;}
    return c;
}
int main(){
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u}){
    const unsigned reserve=4096, duration=unsigned(std::llround(fs*.05))+unsigned(std::llround(fs*.02));
    auto c=std::make_unique<Bridge>(),ref=std::make_unique<Bridge>();auto base=initial(ch);
    ck(c->prepare(fs,ch,reserve,base,true)&&c->adoptedRevision()==1);
    unsigned clock=0;
    auto pump=[&](unsigned n,Bridge* r=nullptr){while(n){const unsigned k=std::min(n,257u);float l[257],rr[257],x[257],y[257];
        for(unsigned j=0;j<k;++j){double t=double(clock++)/fs;l[j]=x[j]=float(.025*std::sin(6283.185307179586*t));rr[j]=y[j]=float(.02*std::cos(12566.370614359172*t));}
        float* p[]{l,rr};float* q[]{x,y};ck(c->process(p,ch,k));if(r)ck(r->process(q,ch,k));
        for(unsigned j=0;j<k;++j){ck(std::isfinite(l[j])&&std::abs(l[j])<2);if(ch==2)ck(std::isfinite(rr[j])&&std::abs(rr[j])<2);if(r){ck(l[j]==x[j]);if(ch==2)ck(rr[j]==y[j]);}}n-=k;}};
    auto a=edit(base,1),b=edit(base,2),z=edit(base,3);
    ck(c->submit(a)==S::accepted);pump(64);ck(c->adoptedRevision()==2);
    ck(c->submit(b)==S::accepted);ck(c->submit(z)==S::accepted);pump(64);ck(c->adoptedRevision()==2);
    pump(2*duration+256);ck(c->adoptedRevision()==4&&c->latencySamples()==reserve);
    c->reset();ck(ref->prepare(fs,ch,reserve,z,true));pump(reserve+8192,ref.get());
    // Same geometry dynamic edits are adopted without another geometry transition.
    auto controls=z;controls.eq.audio.slots[1].gainDb=-3.;controls.eq.dynamics[1].detector.attackMs=30.;ck(c->submit(controls)==S::accepted);pump(64);ck(c->adoptedRevision()==5);
    auto bad=controls;bad.eq.audio.slots[2].q=NAN;ck(c->submit(bad)==S::invalid);
    auto topology=controls;topology.eq.audio.slots[2].enabled=false;ck(c->submit(topology)==S::structural);
    auto mismatch=controls;mismatch.eq.dynamics[1].detector.hz*=1.1;ck(c->submit(mismatch)==S::structural);
    auto unpaired=base;unpaired.eq.dynamics[1].detector.hz*=1.1;ck(!c->prepare(fs,ch,reserve,unpaired,true));ck(c->prepare(fs,ch,reserve,unpaired));unpaired.eq.audio.slots[1].gainDb=2;ck(c->submit(unpaired)==S::accepted);pump(64);ck(c->adoptedRevision()==2);
    auto unsupported=unpaired;unsupported.eq.audio.slots[1].hz*=1.1;unsupported.eq.dynamics[1].detector.hz=unsupported.eq.audio.slots[1].hz;ck(c->submit(unsupported)==S::structural);
 }
 // SPSC stress: full 24-band snapshots, concurrent producer and audio owner.
 auto c=std::make_unique<Bridge>();auto base=initial(2);ck(c->prepare(48000.,2,4096,base,true));
 constexpr unsigned updates=200;std::atomic<bool> done{false},ok{true};std::atomic<unsigned> processed{0};
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);unsigned blocks=0;
 std::thread producer([&]{for(unsigned i=1;i<=updates;++i){
    // Pace the producer on the processed sample timeline rather than sleeps.
    while(processed.load(std::memory_order_acquire)<2*(i-1)){
        if(!ok.load()||std::chrono::steady_clock::now()>deadline){ok.store(false);done.store(true,std::memory_order_release);return;}
        std::this_thread::yield();
    }
    auto result=c->submit(edit(base,i));if(result!=S::accepted){ok.store(false);break;}
 }done.store(true,std::memory_order_release);});
 while(!done.load(std::memory_order_acquire)||c->adoptedRevision()!=updates+1){
    if(!ok.load()||std::chrono::steady_clock::now()>deadline){ok.store(false);break;}
    float l[257],r[257];for(unsigned j=0;j<257;++j){l[j]=float(.03*std::sin(.1*(blocks*257+j)));r[j]=-l[j];}float* p[]{l,r};ck(c->process(p,2,257));++blocks;processed.store(blocks,std::memory_order_release);
    for(unsigned j=0;j<257;++j)ck(std::isfinite(l[j])&&std::isfinite(r[j])&&std::abs(l[j])<2&&std::abs(r[j])<2);
 }
 producer.join();ck(ok.load()&&blocks>=2*(updates-1)&&c->adoptedRevision()==updates+1&&c->latencySamples()==4096);
 // Reset during the last transition must commit the last adopted target.
 c->reset();auto ref=std::make_unique<Bridge>();ck(ref->prepare(48000.,2,4096,edit(base,updates),true));
 for(unsigned k=0;k<32;++k){float l[257],r[257],x[257],y[257];for(unsigned j=0;j<257;++j){l[j]=x[j]=float(.03*std::sin(.13*(k*257+j)));r[j]=y[j]=-l[j];}float* p[]{l,r};float* q[]{x,y};ck(c->process(p,2,257)&&ref->process(q,2,257));for(unsigned j=0;j<257;++j)ck(l[j]==x[j]&&r[j]==y[j]);}
 std::cout<<checks<<" checks passed; "<<updates<<" concurrent 24-band frames, "<<blocks<<" audio blocks\n";
}
