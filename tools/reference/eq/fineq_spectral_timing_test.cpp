#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <thread>
thread_local bool inAudio=false;
thread_local unsigned allocations=0,releases=0;
#ifndef FINEQ_TIMING_NO_ALLOC_PROBE
void* operator new(std::size_t n){if(inAudio)++allocations;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(inAudio&&p)++releases;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
#endif
using namespace synthcat::eq;
int main(){
 unsigned long long checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u}){
    constexpr unsigned n=2048,h=512,bins=n/2+1;
    SpectralBandConfiguration cfg{};auto& b=cfg[0];b.enabled=true;b.envelope={SpectralEnvelopeShape::bell,750.,2.};b.dynamics.lowHz=0.;b.dynamics.highHz=fs*.5;b.dynamics.attackMs=100.;b.dynamics.releaseMs=200.;
    cfg[1]=b;cfg[2]=b;cfg[2].envelope.hz=3000.;
    OptimizedSpectralMultiDynamics engine;ck(engine.prepare(fs,n,4,ch,cfg));const auto ids=engine.timingLeaders();ck(ids[1]==0&&ids[2]==24);
    SpectralTimingMailbox mailbox(fs,h,cfg,ids);
    std::vector<std::complex<double>> l(bins),r(bins);std::vector<double> old(bins);
    auto frame=[&](bool silence){for(unsigned k=0;k<bins;++k)l[k]=r[k]={silence?0.:k%11==0?100.:1.,0.};return SpectralFrame{{l.data(),ch==2?r.data():nullptr},bins,ch,n,h,fs,0};};
    engine.process(frame(false));for(unsigned k=0;k<bins;++k)old[k]=engine.bandAttenuation(0,0,k);
    auto next=cfg;next[0].dynamics.attackMs=3.;ck(!mailbox.submit(next)); // cannot split full alias
    next[1].dynamics.attackMs=3.;next[0].dynamics.releaseMs=next[1].dynamics.releaseMs=20.;ck(mailbox.submit(next));
    next[0].dynamics.attackMs=next[1].dynamics.attackMs=5.;ck(mailbox.submit(next)); // latest wins
    ck(mailbox.revision()==0);auto bad=next;bad[0].envelope.q=3.;ck(!mailbox.submit(bad));bad=next;bad[0].dynamics.releaseMs=std::numeric_limits<double>::quiet_NaN();ck(!mailbox.submit(bad));
    inAudio=true;mailbox.consume(engine);engine.process(frame(false));inAudio=false;ck(mailbox.revision()==2);
    const double a0=-std::expm1(-1000.*h/(fs*100.)),a1=-std::expm1(-1000.*h/(fs*5.));
    const double r1=-std::expm1(-1000.*h/(fs*20.));bool active=false;
    for(unsigned k=0;k<bins;++k){const double expected=old[k]+(old[k]/a0-old[k])*a1;ck(std::abs(engine.bandAttenuation(0,0,k)-expected)<1e-11);ck(engine.bandAttenuation(1,0,k)==engine.bandAttenuation(0,0,k));old[k]=engine.bandAttenuation(0,0,k);active|=old[k]>0.;}ck(active);
    inAudio=true;engine.process(frame(true));inAudio=false;
    for(unsigned k=0;k<bins;++k)ck(std::abs(engine.bandAttenuation(0,0,k)-old[k]*(1.-r1))<1e-11);
    // Timing proposals at a partially processed hop must not appear until capture.
    StagedSpectralEngine staged;ck(staged.prepare(fs,n,4,ch,cfg));std::array<double,h> dl{},dr{};
    ck(staged.process(dl.data(),ch==2?dr.data():nullptr,h/2));ck(staged.submitTiming(next));ck(staged.timingRevision()==0);
    inAudio=true;const bool first=staged.process(dl.data(),ch==2?dr.data():nullptr,h/2);inAudio=false;ck(first&&staged.timingRevision()==1);ck(staged.latency()==n+h);
    // Automatic host controller: same bank, latest timing accepted, no reset.
    auto c=std::make_unique<AutomaticEQHostController>();AutomaticHostControls raw;raw.budgetChoice=2;
    auto& band=raw.fixed.base.bands[7];band[enabled]=1;band[hz]=750;band[range]=-18;raw.fixed.nodeModes[7]=1;
    ck(c->prepare(fs,ch,raw));auto edit=raw;edit.fixed.base.bands[7][attack]=5.;edit.fixed.base.bands[7][release]=20.;ck(spectralTimingOnly(edit,raw));
    auto structural=edit;structural.fixed.base.bands[7][q]=2.;structural.fixed.base.bands[7][gain]=-1.;ck(!spectralTimingOnly(structural,edit));
    float lbuf[257],rbuf[257];float* ptr[]{lbuf,rbuf};unsigned clock=0;
    auto feed=[&](unsigned total){for(unsigned off=0;off<total;){unsigned len=std::min(257u,total-off);for(unsigned j=0;j<len;++j){double t=double(clock++)/fs;lbuf[j]=rbuf[j]=float(.3*std::sin(6.283185307179586*750*t));}inAudio=true;const bool ok=c->processFloat(ptr,ch,int(len),[](int,unsigned)noexcept{return KeyPair{};});inAudio=false;ck(ok);for(unsigned j=0;j<len;++j)ck(std::isfinite(lbuf[j])&&(ch==1||lbuf[j]==rbuf[j]));off+=len;}};
    feed(16384);auto display=std::make_unique<EQDisplaySnapshot>();ck(c->tryReadDisplay(*display)&&display->spectral.frames>0);auto before=display->spectral.frames;
    c->observe(edit);c->observe(edit);ck(c->acceptedRevision()==2&&c->activeBank().revision==1&&c->requestedBank().revision==1);
    edit.fixed.base.bands[7][attack]=10.;c->observe(edit);c->observe(edit);ck(c->acceptedRevision()==3&&c->requestedBank().revision==1);
    feed(unsigned(fs*.07)+2048);ck(c->tryReadDisplay(*display)&&display->incrementalRevision==2&&display->spectral.frames>before&&display->spectralNodeActive[7]);ck(c->latencySamples()==12000);
    c->observe(structural);c->observe(structural);ck(c->acceptedRevision()==4&&c->requestedBank().revision==2); // non-neutral gain edit still structural
 }
 // Actual SPSC contention: coalescing is allowed, but revisions must be
 // monotonic and the final complete snapshot must always be adopted.
 {
    SpectralBandConfiguration cfg{};cfg[0].enabled=true;cfg[0].envelope={SpectralEnvelopeShape::bell,1000.,1.};
    OptimizedSpectralMultiDynamics engine;ck(engine.prepare(48000.,2048,4,2,cfg));
    SpectralTimingMailbox mailbox(48000.,512,cfg,engine.timingLeaders());
    std::atomic<bool> done{false},valid{true};
    std::thread producer([&]{auto next=cfg;for(unsigned i=0;i<10000;++i){next[0].dynamics.attackMs=1.+i%100;next[0].dynamics.releaseMs=20.+i%200;if(!mailbox.submit(next))valid.store(false);}done.store(true,std::memory_order_release);});
    std::uint64_t last=0;bool monotonic=true;
    do{inAudio=true;mailbox.consume(engine);inAudio=false;const auto revision=mailbox.revision();monotonic&=revision>=last;last=revision;std::this_thread::yield();}while(!done.load(std::memory_order_acquire));
    producer.join();inAudio=true;mailbox.consume(engine);inAudio=false;
    ck(valid.load()&&monotonic&&mailbox.revision()==10000);
 }
#ifndef FINEQ_TIMING_NO_ALLOC_PROBE
 ck(allocations==0&&releases==0);std::cout<<checks<<" checks passed; new/delete="<<allocations<<"/"<<releases<<'\n';
#else
 std::cout<<checks<<" checks passed (allocator interception disabled for sanitizers)\n";
#endif
}
