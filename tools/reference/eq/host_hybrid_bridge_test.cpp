#include "Source/DSP/EQ/HostHybridBridge.h"
#include "Source/DSP/EQ/EQHostControls.h"
#include "Source/DSP/Sidechain/SidechainHistory.h"
#include <iostream>
#include <thread>
#include <cstdlib>
#include <vector>
using namespace synthcat::eq;
using H=synthcat::dsp::SidechainHistory;
unsigned long long checks=0;
void check(bool x){++checks;if(!x){std::cerr<<"failed at "<<checks<<'\n';std::abort();}}
AdaptiveHybridConfiguration config(double gain,bool dyn=false){AdaptiveHybridConfiguration c;auto& s=c.audio.slots[0];s.enabled=true;s.gainDb=gain;s.hz=1000;s.q=1.;auto& d=c.dynamics[0];d.enabled=dyn;d.detector.hz=1000;d.detector.thresholdDb=-40;d.detector.rangeDb=-12;d.source=KeySource::external;return c;}
int main(){
 {HostControls c; AdaptiveHybridConfiguration out;PhaseMode m;check(decodeHostControls(c,2,out,m));check(m==PhaseMode::minimum);for(auto& s:out.audio.slots)check(!s.enabled);
 for(unsigned i=0;i<slotCount;++i){c.bands[i][enabled]=1;c.bands[i][gain]=float(i)-12;c.bands[i][dynamic]=1;c.bands[i][source]=float(i%3);}
 c.phase=1;check(decodeHostControls(c,2,out,m));check(m==PhaseMode::analogExperimental);for(unsigned i=0;i<slotCount;++i){check(out.audio.slots[i].enabled);check(out.audio.slots[i].gainDb==float(i)-12);check(out.dynamics[i].enabled);check(unsigned(out.dynamics[i].source)==i%3);}
 c.bands[0][shape]=3;check(!decodeHostControls(c,2,out,m));c.bands[0][shape]=0;c.bands[0][placement]=4;check(!decodeHostControls(c,1,out,m));check(decodeHostControls(c,2,out,m));c.bands[0][gain]=std::numeric_limits<float>::quiet_NaN();check(!decodeHostControls(c,2,out,m));check(c==c);}

 for(double fs:{44100.,48000.,96000.,192000.})for(unsigned ch:{1u,2u}){
    HostHybridBridge b;PhaseHybridSlotEngine ref;auto c=config(6.,true);check(b.prepare(fs,ch,c));check(ref.configure(fs,ch,c));
    H history;check(history.prepare(333,2048));std::vector<float> l(2048),r(2048),pre(2048),ext(2048);std::vector<double> rl(2048),rr(2048);std::vector<KeyPair> keys(2048);
    unsigned offset=0;
    for(int j=0;j<20;++j){int n=1+(j*173)%2048;for(int i=0;i<n;++i){l[i]=float(.1*std::sin((offset+i)*.13));r[i]=float(.08*std::cos((offset+i)*.07));pre[i]=l[i];ext[i]=float(.4*std::sin((offset+i)*2*3.141592653589793*1000/fs));rl[i]=l[i];rr[i]=r[i];}
      check(history.capture({pre.data(),nullptr},{ext.data(),nullptr},n));auto read=[&](int i){auto p=history.read(H::Source::pre,333,i),e=history.read(H::Source::external,333,i);return KeyPair{{p.left,p.right,p.channels},{e.left,e.right,e.channels}};};for(int i=0;i<n;++i)keys[i]=read(i);
      float* ptr[]={l.data(),r.data()};check(b.processFloat(ptr,ch,n,read));check(ref.processBlock(rl.data(),ch==2?rr.data():nullptr,n,keys.data()));for(int i=0;i<n;++i){check(l[i]==float(rl[i]));if(ch==2)check(r[i]==float(rr[i]));}offset+=n;
    }
    auto next=config(-9.);check(b.submit(next,PhaseMode::analogExperimental)==HostHybridBridge::Submit::accepted);PhaseHybridSlotEngine target;check(target.configure(fs,ch,next,PhaseMode::analogExperimental));
    auto bad=next;bad.audio.slots[0].q=0.;check(b.submit(bad,PhaseMode::minimum)==HostHybridBridge::Submit::invalid);
    unsigned total=b.warmFrames()+b.fadeIntervals()+1000;
    for(unsigned i=0;i<total;++i){double l0=.2*std::sin(i*.1),r0=.1*std::cos(i*.1);auto a=ref.process({l0,r0}),t=target.process({l0,r0});double w=0;if(i>=b.warmFrames()){double u=std::min(1.,double(i-b.warmFrames())/b.fadeIntervals());w=u*u*(3-2*u);}check(b.processBlock(&l0,ch==2?&r0:nullptr,1));check(std::abs(l0-((1-w)*a.left+w*t.left))<1e-12);if(ch==2)check(std::abs(r0-((1-w)*a.right+w*t.right))<1e-12);}
    check(b.appliedRevision()==2);b.reset();target.reset();double x=.2,y=.3;auto t=target.process({x,y});check(b.processBlock(&x,ch==2?&y:nullptr,1));check(x==t.left);if(ch==2)check(y==t.right);
 }
 {HostHybridBridge z;check(z.prepare(48000,2,config(0.,true)));float l[256]{},r[256]{};float* p[]{l,r};
 for(int j=0;j<100;++j){check(z.processFloat(p,2,256,[&](int i){double x=.9*std::sin((j*256+i)*.13);return KeyPair{{},{x,-x,2}};}));for(int i=0;i<256;++i){check(l[i]==0.f);check(r[i]==0.f);}}
 l[0]=std::numeric_limits<float>::infinity();r[0]=std::numeric_limits<float>::quiet_NaN();check(z.processFloat(p,2,1,[](int){return KeyPair{};}));check(std::isfinite(l[0])&&std::isfinite(r[0]));}
 HostHybridBridge b;check(b.prepare(8000,2,config(0.)));std::atomic<bool> done{false};std::atomic<unsigned> accepted{0};std::thread producer([&]{for(unsigned i=0;i<200;++i){auto result=b.submit(config(double(i%19)-9),PhaseMode::minimum);while(result==HostHybridBridge::Submit::busy){std::this_thread::yield();result=b.submit(config(double(i%19)-9),PhaseMode::minimum);}if(result!=HostHybridBridge::Submit::accepted)std::abort();++accepted;}done.store(true,std::memory_order_release);});
 unsigned n=0;while(!done.load(std::memory_order_acquire)||b.appliedRevision()!=accepted.load()+1){double l[256],r[256];for(int i=0;i<256;++i){l[i]=.01;r[i]=-.01;}if(++n%11==0&&!done.load())b.reset();check(b.processBlock(l,r,256));for(int i=0;i<256;++i)check(std::isfinite(l[i])&&std::isfinite(r[i]));}producer.join();check(accepted==200);check(b.appliedRevision()==201);std::cout<<checks<<" checks, 200 concurrent updates, 0 failures\n";
}
