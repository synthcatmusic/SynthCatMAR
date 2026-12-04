#include "Source/DSP/EQ/InteractiveHybridEQBridge.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>
using namespace synthcat::eq;
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
using B=InteractiveHybridEQBridge;using S=B::Submit;
FixedEQConfiguration config(double fs,unsigned ch,unsigned step){
    FixedEQConfiguration c;
    for(unsigned i=0;i<slotCount;++i){auto& b=c.eq.audio.slots[i];auto& d=c.eq.dynamics[i];
        b.enabled=true;b.shape=static_cast<SlotShape>(i%3);b.placement=ch==1?Placement::stereo:static_cast<Placement>(i%5);
        b.hz=std::min(fs*.45,35.*std::pow(1.29,double(i))*std::exp2(double(step%9)*.06));
        b.q=.8+double((step+i)%13)*.11;b.gainDb=(double((step+i)%9)-4.)*.35;
        d.enabled=i%2==1;d.detector.hz=b.hz;d.detector.q=b.q;d.detector.thresholdDb=-38.;d.detector.ratio=2.;d.detector.rangeDb=-3.;
    }
    return c;
}
int main(){
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u}){
    auto b=std::make_unique<B>();auto initial=config(fs,ch,0);ck(b->prepare(fs,ch,12000,initial,true));ck(b->latencySamples()==12000);
    auto incompatible=initial;incompatible.eq.dynamics[1].detector.hz+=1.;auto guard=std::make_unique<B>();ck(!guard->prepare(fs,ch,12000,incompatible,true));ck(guard->prepare(fs,ch,12000,incompatible));
    unsigned clock=0;double max=0.;auto feed=[&](unsigned n, B* ref=nullptr){while(n){unsigned k=std::min(n,257u);float l[257],r[257],x[257],y[257];
        for(unsigned j=0;j<k;++j){double t=double(clock++)/fs;l[j]=x[j]=float(.012*std::sin(6283.185307179586*t));r[j]=y[j]=float(.009*std::cos(12566.370614359172*t));}
        float* p[]{l,r};ck(b->process(p,ch,k));if(ref){float* q[]{x,y};ck(ref->process(q,ch,k));}
        for(unsigned j=0;j<k;++j){ck(std::isfinite(l[j])&&std::abs(l[j])<1.);max=std::max(max,std::abs(double(l[j])));if(ch==2)ck(std::isfinite(r[j])&&std::abs(r[j])<1.);if(ref){ck(l[j]==x[j]);if(ch==2)ck(r[j]==y[j]);}}n-=k;}};
    feed(12000);for(unsigned i=1;i<=80;++i){auto c=config(fs,ch,i);ck(b->submit(c)==S::accepted);feed(257);}
    auto last=config(fs,ch,81);ck(b->submit(last)==S::accepted);feed(unsigned(fs*.16)+256);ck(b->adoptedRevision()==82);ck(b->latencySamples()==12000);
    // Reset commits any local transition; compare the fully adopted state after reset.
    b->reset();auto reference=std::make_unique<B>();ck(reference->prepare(fs,ch,12000,last));feed(20000,reference.get());
    auto bad=last;bad.eq.audio.slots[0].q=0.;ck(b->submit(bad)==S::invalid);bad=last;bad.eq.audio.slots[0].shape=SlotShape::notch;ck(b->submit(bad)==S::structural);
    // Single control producer, single audio owner. Fixed number of submissions;
    // eventual latest frame must be adopted, independent of scheduling.
    std::atomic<bool> done{false},ok{true};std::atomic<unsigned> accepted{0};
    std::thread producer([&]{for(unsigned i=82;i<202;++i){auto c=config(fs,ch,i);auto s=b->submit(c);while(s==S::busy){std::this_thread::yield();s=b->submit(c);}if(s!=S::accepted){ok=false;break;}++accepted;}done=true;});
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
    while(!done.load()&&std::chrono::steady_clock::now()<deadline)feed(257);
    producer.join();ck(ok&&accepted==120);feed(unsigned(fs*.16)+256);ck(b->adoptedRevision()==202);ck(b->latencySamples()==12000);
    b->reset();ck(reference->prepare(fs,ch,12000,config(fs,ch,201)));feed(20000,reference.get());
    std::cout<<fs<<" Hz / "<<ch<<"ch: 201 updates, 24 bands, peak "<<max<<"\n";
 }
 std::cout<<checks<<" checks passed\n";
}
