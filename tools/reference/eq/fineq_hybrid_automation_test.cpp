#include "Source/DSP/EQ/InteractiveHybridEQBridge.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <new>
#include <thread>
using namespace synthcat::eq;
using Bridge=InteractiveHybridEQBridge;
using Submit=Bridge::Submit;
static thread_local bool track=false;
static thread_local unsigned allocations=0,deallocations=0;
#ifndef MAR_DISABLE_ALLOC_PROBE
#if defined(_MSC_VER)
#define MAR_NOINLINE __declspec(noinline)
#else
#define MAR_NOINLINE __attribute__((noinline))
#endif
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
MAR_NOINLINE void operator delete(void* p)noexcept{if(track&&p)++deallocations;std::free(p);}
MAR_NOINLINE void operator delete[](void* p)noexcept{::operator delete(p);}
MAR_NOINLINE void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
MAR_NOINLINE void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
#endif
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
FixedEQConfiguration make(unsigned step,unsigned ch){
    FixedEQConfiguration c;
    for(unsigned i=0;i<slotCount;++i){
        auto& b=c.eq.audio.slots[i];auto& d=c.eq.dynamics[i];b.enabled=true;
        b.shape=static_cast<SlotShape>(i%3);b.placement=ch==1?Placement::stereo:static_cast<Placement>(i%5);
        b.hz=160.*std::exp2(double(i)/4.)*(.8+.05*double((step+i)%9));
        b.q=.5+.15*double((step+i)%12);b.gainDb=.2*(int((step+i)%9)-4);
        d.enabled=i%2==1;d.detector.hz=b.hz;d.detector.q=b.q;
        d.detector.thresholdDb=-44.+double(step%8);d.detector.ratio=2.;d.detector.rangeDb=-1.;
        d.detector.attackMs=5.+double(step%7);d.source=static_cast<KeySource>((step+i)%3);
    }return c;
}
int main(){
 constexpr unsigned updates=300,reserve=12000;
 unsigned long long processed=0;double worst=0.;
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u}){
    auto b=std::make_unique<Bridge>();auto initial=make(0,ch);ck(b->prepare(fs,ch,reserve,initial,true));
    ck(b->latencySamples()==reserve&&b->adoptedRevision()==1);
    auto bad=initial;bad.eq.audio.slots[2].q=NAN;ck(b->submit(bad)==Submit::invalid);
    bad=initial;bad.eq.audio.slots[2].shape=SlotShape::lowCut;ck(b->submit(bad)==Submit::structural);
    bad=initial;bad.eq.dynamics[1].detector.mode=DynamicDetectorMode::rms;ck(b->submit(bad)==Submit::structural);
    bad=initial;bad.eq.dynamics[1].detector.hz+=1;ck(b->submit(bad)==Submit::structural);
    // All 24 bands in one complete frame, including static zero crossings.
    unsigned clock=0;
    auto sample=[&](unsigned i){const double t=double(i)/fs;return StereoFrame{.08*std::sin(6283.185307179586*t)+.06*std::cos(12566.370614359172*t),.07*std::cos(3141.592653589793*t)};};
    auto keys=[&](unsigned i){auto x=sample(i);return KeyPair{{x.left*.4,x.right*.4,ch},{x.right*.6,x.left*.6,ch}};};
    auto pump=[&](unsigned n){float l[257],r[257];for(unsigned j=0;j<n;++j){auto x=sample(clock+j);l[j]=float(x.left);r[j]=float(x.right);}auto read=[&](int i,unsigned){return keys(clock+unsigned(i));};float* p[]{l,r};
        const auto start=std::chrono::steady_clock::now();track=true;const bool ok=b->processFloat(p,ch,n,read);track=false;
        worst=std::max(worst,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());ck(ok);
        for(unsigned j=0;j<n;++j){ck(std::isfinite(l[j])&&std::abs(l[j])<2.f);if(ch==2)ck(std::isfinite(r[j])&&std::abs(r[j])<2.f);}clock+=n;processed+=n;};
    ck(b->submit(make(1,ch))==Submit::accepted);pump(64);ck(b->adoptedRevision()==2);
    ck(b->submit(make(2,ch))==Submit::accepted);ck(b->submit(make(3,ch))==Submit::accepted);pump(64);ck(b->adoptedRevision()==2);
    // A producer changes all slots concurrently with actual audio processing.
    std::atomic<bool> start{false},done{false};std::atomic<unsigned> accepted{0};
    std::thread producer([&]{while(!start.load(std::memory_order_acquire))std::this_thread::yield();
        for(unsigned i=4;i<updates+4;++i){auto c=make(i,ch);auto s=b->submit(c);while(s==Submit::busy){std::this_thread::yield();s=b->submit(c);}if(s!=Submit::accepted)std::abort();accepted.fetch_add(1,std::memory_order_release);if(i%8==0)std::this_thread::yield();}done.store(true,std::memory_order_release);});
    start.store(true,std::memory_order_release);const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    unsigned blocks=0;while(!done.load(std::memory_order_acquire)||b->adoptedRevision()!=updates+4){ck(std::chrono::steady_clock::now()<deadline);pump(1+(++blocks*73)%257);}
    producer.join();ck(accepted==updates&&b->latencySamples()==reserve);
    for(unsigned n=0;n<unsigned(fs*.2)+reserve;n+=257)pump(257);
    // Stopped-state reset: compare exact final output against a fresh engine
    // with an independent explicit PDC ring. Verifies the complete latest frame.
    const auto target=make(updates+3,ch);auto oracle=std::make_unique<AdaptiveHybridSlotEngine>();ck(oracle->configure(fs,ch,target.eq));
    std::vector<float> delayL(reserve),delayR(reserve);unsigned cursor=0;
    track=true;b->reset();track=false;clock=0;
    for(unsigned off=0;off<reserve+4096;){const unsigned n=std::min(257u,reserve+4096-off);float l[257],r[257];double x[257],y[257];KeyPair k[257];
        for(unsigned j=0;j<n;++j){auto s=sample(clock+j);x[j]=l[j]=float(s.left);y[j]=r[j]=float(s.right);k[j]=keys(clock+j);}
        auto read=[&](int i,unsigned){return k[i];};float* ptr[]{l,r};track=true;const auto ok=b->processFloat(ptr,ch,n,read);track=false;ck(ok);ck(oracle->processBlock(x,ch==2?y:nullptr,n,k));
        for(unsigned j=0;j<n;++j){ck(l[j]==delayL[cursor]);delayL[cursor]=float(x[j]);if(ch==2){ck(r[j]==delayR[cursor]);delayR[cursor]=float(y[j]);}if(++cursor==reserve)cursor=0;}clock+=n;off+=n;processed+=n;
    }
    std::cout<<fs<<" Hz / "<<ch<<"ch: "<<accepted.load()<<" concurrent frames; final revision "<<b->adoptedRevision()<<"; exact recall and delay\n";
 }
 // Preserve legacy independently tuned detector geometry for gain/control edits.
 auto legacy=make(0,2);legacy.eq.dynamics[1].detector.q=3.;auto b=std::make_unique<Bridge>();ck(b->prepare(48000.,2,0,legacy));
 legacy.eq.audio.slots[1].gainDb=-3.;ck(b->submit(legacy)==Submit::accepted);
 legacy.eq.audio.slots[1].q=4.;ck(b->submit(legacy)==Submit::structural);
#ifndef MAR_DISABLE_ALLOC_PROBE
 ck(allocations==0&&deallocations==0);
 std::cout<<"audio-thread new/delete: "<<allocations<<'/'<<deallocations<<'\n';
#endif
 std::cout<<checks<<" checks passed; "<<processed<<" processed frames; worst callback "<<worst<<" ms (diagnostic)\n";
}
