#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <thread>
using namespace synthcat::eq;
int main(){
 unsigned long long checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u})for(unsigned n:{1024u,8192u})for(unsigned overlap:{2u,8u}){
    const unsigned h=n/overlap,bins=n/2+1;
    SpectralBandConfiguration cfg{};auto& b=cfg[0];b.enabled=true;b.envelope={SpectralEnvelopeShape::bell,750.,2.};b.dynamics.lowHz=0.;b.dynamics.highHz=fs*.5;b.dynamics.attackMs=50.;b.dynamics.releaseMs=100.;
    cfg[1]=b;cfg[2]=b;cfg[2].envelope={SpectralEnvelopeShape::highShelf,3000.,1.};cfg[2].dynamics.attackMs=20.;cfg[3]=b;cfg[3].source=KeySource::external;cfg[3].envelope.hz=2000.;cfg[4]=b;cfg[4].envelope={};cfg[4].dynamics.highHz=3000.;
    OptimizedSpectralMultiDynamics engine;ck(engine.prepare(fs,n,overlap,ch,cfg));SpectralTimingMailbox mailbox(fs,h,cfg,engine.timingLeaders(),n);ck(engine.timingLeaders()[1]==0);
    std::vector<std::complex<double>> l(bins),r(bins),key(bins);std::vector<double> history(5*ch*bins);
    unsigned frameIndex=0;auto frame=[&]{for(unsigned k=0;k<bins;++k){l[k]={k%11==0?100.:1.,.2};r[k]={k%13==0?80.:2.,.1};key[k]={k%7==0?90.:1.,0.};}return SpectralFrame{{l.data(),ch==2?r.data():nullptr},bins,ch,n,h,fs,frameIndex};};
    auto ext=[&]{return frameIndex%2?SpectralFrame{{key.data(),nullptr},bins,1,n,h,fs,frameIndex}:SpectralFrame{};};
    auto next=cfg;auto bad=cfg;bad[0].dynamics.maxCutDb=8;ck(!mailbox.submit(bad,true));bad[1]=bad[0];ck(!mailbox.submit(bad));bad=cfg;bad[2].dynamics.maxCutDb=0;ck(!mailbox.submit(bad,true));bad[2].dynamics.maxCutDb=std::numeric_limits<double>::quiet_NaN();ck(!mailbox.submit(bad,true));bad=cfg;bad[4].dynamics.maxCutDb=8;ck(!mailbox.submit(bad,true));
    for(double depth:{12.,4.,22.,12.,1.,30.,12.}){
        next[2].dynamics.maxCutDb=depth;next[0].dynamics.maxCutDb=next[1].dynamics.maxCutDb=depth==22.?7.:12.;next[2].dynamics.attackMs=depth==4.?5.:20.;next[2].envelope.q=depth==30.?2.:1.;
        ck(mailbox.submit(next,true));mailbox.consume(engine);ck(mailbox.revision()==frameIndex+1);
        SpectralMultiDynamics oracle;ck(oracle.prepare(fs,n,overlap,ch,next));oracle.process(frame(),{},ext());engine.process(frame(),{},ext());
        for(unsigned c=0;c<ch;++c)for(unsigned k=0;k<bins;++k){double combined=0.;for(unsigned i=0;i<5;++i){const auto& d=next[i].dynamics;const double a=-std::expm1(-1000.*h/(fs*d.attackMs)),rCoeff=-std::expm1(-1000.*h/(fs*d.releaseMs));auto& old=history[(i*ch+c)*bins+k];const double goal=oracle.bandAttenuation(i,c,k)/a;old+=(goal-old)*(goal>old?a:rCoeff);if(old<1e-12)old=0.;ck(std::abs(engine.bandAttenuation(i,c,k)-old)<1e-10);combined=std::max(combined,old);}ck(std::abs(engine.attenuation(c,k)-combined)<1e-10);}
        ++frameIndex;
    }
    engine.reset();engine.process(frame(),{},ext());SpectralMultiDynamics oracle;ck(oracle.prepare(fs,n,overlap,ch,next));oracle.process(frame(),{},ext());for(unsigned i=0;i<5;++i)for(unsigned c=0;c<ch;++c)for(unsigned k=0;k<bins;++k)ck(engine.bandAttenuation(i,c,k)==oracle.bandAttenuation(i,c,k));
 }
 for(double fs:{44100.,48000.,96000.,192000.})for(unsigned ch:{1u,2u}){
    auto c=std::make_unique<AutomaticEQHostController>();AutomaticHostControls raw;raw.budgetChoice=2;
    for(unsigned i:{0u,7u}){auto& b=raw.fixed.base.bands[i];b[enabled]=1;b[hz]=i?750.f:3000.f;b[range]=-18;b[gain]=-1;raw.fixed.nodeModes[i]=1;}
    ck(c->prepare(fs,ch,raw));auto edit=raw;edit.fixed.base.bands[7][range]=-3;ck(spectralDepthOnly(edit,raw));c->observe(edit);c->observe(edit);ck(c->acceptedRevision()==2&&c->requestedBank().revision==1);
    edit.fixed.base.bands[7][attack]=5;c->observe(edit);c->observe(edit);ck(c->acceptedRevision()==3&&c->requestedBank().revision==1);
    float l[257],r[257];float* ptr[]{l,r};unsigned count=0;
    for(unsigned off=0;off<24000;off+=257){for(unsigned i=0;i<257;++i){double t=double(count++)/fs;l[i]=r[i]=float(.3*std::sin(6.283185307179586*750*t));}ck(c->processFloat(ptr,ch,257,[](int,unsigned)noexcept{return KeyPair{};}));for(unsigned i=0;i<257;++i)ck(std::isfinite(l[i])&&(ch==1||l[i]==r[i]));}
    auto display=std::make_unique<EQDisplaySnapshot>();ck(c->tryReadDisplay(*display)&&display->incrementalRevision==2&&display->spectralNodeActive[7]&&display->spectralNodePeak[7]>0.f);ck(c->latencySamples()==12000&&c->activeBank().revision==1);
    auto zero=edit;zero.fixed.base.bands[7][range]=0;ck(!spectralDepthOnly(zero,edit));c->observe(zero);c->observe(zero);ck(c->requestedBank().revision==2);
    c->observe(edit);c->observe(edit);ck(c->requestedBank().revision==3); // activation from zero
 }
 {
    SpectralBandConfiguration cfg{};cfg[0].enabled=true;cfg[0].envelope={SpectralEnvelopeShape::bell,1000.,1.};cfg[1]=cfg[0];cfg[1].envelope.hz=2000.;
    OptimizedSpectralMultiDynamics engine;ck(engine.prepare(48000.,1024,4,2,cfg));SpectralTimingMailbox mailbox(48000.,256,cfg,engine.timingLeaders(),1024);
    std::atomic<bool> done{false},valid{true};auto next=cfg;
    std::thread producer([&]{for(unsigned i=0;i<2000;++i){next[1].dynamics.maxCutDb=i%2?12.:4.;if(!mailbox.submit(next,true))valid.store(false);}done.store(true,std::memory_order_release);});
    std::vector<std::complex<double>> l(513),r(513);auto frame=[&]{for(unsigned k=0;k<513;++k)l[k]=r[k]={k%11==0?100.:1.,0.};return SpectralFrame{{l.data(),r.data()},513,2,1024,256,48000.,0};};
    std::uint64_t last=0;bool monotonic=true;do{mailbox.consume(engine);engine.process(frame());auto revision=mailbox.revision();monotonic&=revision>=last;last=revision;}while(!done.load(std::memory_order_acquire));producer.join();mailbox.consume(engine);ck(valid.load()&&monotonic&&mailbox.revision()==2000);engine.reset();engine.process(frame());SpectralMultiDynamics oracle;ck(oracle.prepare(48000.,1024,4,2,next));oracle.process(frame());for(unsigned i=0;i<2;++i)for(unsigned k=0;k<513;++k)ck(engine.bandAttenuation(i,0,k)==oracle.bandAttenuation(i,0,k));
 }
 std::cout<<checks<<" checks passed\n";
}
